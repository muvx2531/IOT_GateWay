#include "auth_service.h"

#include "sha256.h"

#include <string.h>
#include <stdio.h>

#define SESSION_INACTIVITY_TIMEOUT_MS  (60UL * 60UL * 1000UL)
#define MIN_LOGIN_INTERVAL_MS          1000UL

/* Placeholder credential -- see header comment. Default password is
   "GatewayEngineer2026!"; salt/verifier were precomputed offline with the
   exact same domain-separated encoding AuthService_Login() reproduces below. */
static const uint8_t kDomainSeparator[] = { 'I','O','T','G','W','C','R','E','D','1' };
static const uint8_t kSalt[16] = {
  0x4a,0x1e,0x9c,0x77,0x2b,0xf0,0x63,0xd5,0x88,0x1a,0xc4,0x3e,0x91,0x0d,0x6f,0xb2
};
static const uint8_t kVerifier[SHA256_DIGEST_SIZE] = {
  0x38,0x42,0x4c,0xbf,0xd0,0x69,0xf4,0xcd,0xbe,0x7d,0xfc,0xbe,0x74,0xec,0xa2,0xe6,
  0xc8,0x7d,0xa4,0x6e,0x6d,0xd3,0x8d,0x1d,0x9a,0xba,0x99,0x4e,0x1e,0x5b,0x40,0x1e
};

static RNG_HandleTypeDef *authRng;
static uint32_t lastLoginAttemptTick;

typedef struct
{
  bool active;
  uint8_t sessionToken[16];
  uint8_t csrfToken[16];
  uint32_t expiryTick;
} AuthSession;

static AuthSession session;

static void ToHex(const uint8_t *data, size_t length, char *out)
{
  static const char digits[] = "0123456789abcdef";
  for (size_t i = 0U; i < length; ++i)
  {
    out[i * 2U] = digits[data[i] >> 4];
    out[i * 2U + 1U] = digits[data[i] & 0x0FU];
  }
  out[length * 2U] = '\0';
}

static bool FromHex(const char *hex, size_t hexLength, uint8_t *out, size_t outLength)
{
  if (hexLength != outLength * 2U) return false;
  for (size_t i = 0U; i < outLength; ++i)
  {
    unsigned int byte;
    if (sscanf(&hex[i * 2U], "%2x", &byte) != 1) return false;
    out[i] = (uint8_t)byte;
  }
  return true;
}

static bool GenerateRandomBytes(uint8_t *out, size_t length)
{
  for (size_t offset = 0U; offset < length; offset += 4U)
  {
    uint32_t value;
    if (HAL_RNG_GenerateRandomNumber(authRng, &value) != HAL_OK)
    {
      return false;
    }
    size_t remaining = length - offset;
    memcpy(&out[offset], &value, (remaining < 4U) ? remaining : 4U);
  }
  return true;
}

/* Constant-time-ish comparison: always scans the full length regardless of an
   early mismatch, avoiding the most obvious short-circuit timing signal. */
static bool ConstantTimeEquals(const uint8_t *a, const uint8_t *b, size_t length)
{
  uint8_t diff = 0U;
  for (size_t i = 0U; i < length; ++i)
  {
    diff |= (uint8_t)(a[i] ^ b[i]);
  }
  return diff == 0U;
}

static bool ExtractCookieToken(const char *cookieHeader, uint8_t *out16)
{
  const char *cursor;
  char hex[AUTH_TOKEN_HEX_LEN + 1U];

  if (cookieHeader == NULL) return false;
  cursor = strstr(cookieHeader, "session=");
  if (cursor == NULL) return false;
  cursor += strlen("session=");
  for (size_t i = 0U; i < AUTH_TOKEN_HEX_LEN; ++i)
  {
    if ((cursor[i] == '\0') || (cursor[i] == ';')) return false;
    hex[i] = cursor[i];
  }
  hex[AUTH_TOKEN_HEX_LEN] = '\0';
  return FromHex(hex, AUTH_TOKEN_HEX_LEN, out16, 16U);
}

void AuthService_Init(RNG_HandleTypeDef *rng)
{
  authRng = rng;
  memset(&session, 0, sizeof(session));
  lastLoginAttemptTick = 0U;
}

AuthLoginStatus AuthService_Login(const char *password, char *sessionTokenHex,
                                  char *csrfTokenHex)
{
  uint32_t now = HAL_GetTick();
  size_t passwordLength;
  uint8_t encoding[sizeof(kDomainSeparator) + 1U + sizeof(kSalt) + 1U + 128U];
  size_t encodingLength;
  uint8_t digest[SHA256_DIGEST_SIZE];

  if (session.active && ((now - session.expiryTick) < SESSION_INACTIVITY_TIMEOUT_MS))
  {
    return AUTH_LOGIN_BUSY;
  }
  if ((now - lastLoginAttemptTick) < MIN_LOGIN_INTERVAL_MS)
  {
    return AUTH_LOGIN_RATE_LIMITED;
  }
  lastLoginAttemptTick = now;

  passwordLength = strlen(password);
  if (passwordLength > 128U) passwordLength = 128U;

  encodingLength = 0U;
  memcpy(&encoding[encodingLength], kDomainSeparator, sizeof(kDomainSeparator));
  encodingLength += sizeof(kDomainSeparator);
  encoding[encodingLength++] = (uint8_t)sizeof(kSalt);
  memcpy(&encoding[encodingLength], kSalt, sizeof(kSalt));
  encodingLength += sizeof(kSalt);
  encoding[encodingLength++] = (uint8_t)passwordLength;
  memcpy(&encoding[encodingLength], password, passwordLength);
  encodingLength += passwordLength;

  Sha256_Compute(encoding, encodingLength, digest);
  if (!ConstantTimeEquals(digest, kVerifier, SHA256_DIGEST_SIZE))
  {
    return AUTH_LOGIN_BAD_PASSWORD;
  }

  if (!GenerateRandomBytes(session.sessionToken, sizeof(session.sessionToken)) ||
      !GenerateRandomBytes(session.csrfToken, sizeof(session.csrfToken)))
  {
    memset(&session, 0, sizeof(session));
    return AUTH_LOGIN_RNG_FAILURE;
  }
  session.active = true;
  session.expiryTick = now;
  ToHex(session.sessionToken, sizeof(session.sessionToken), sessionTokenHex);
  ToHex(session.csrfToken, sizeof(session.csrfToken), csrfTokenHex);
  return AUTH_LOGIN_OK;
}

void AuthService_GetCsrfHex(char *csrfTokenHex)
{
  ToHex(session.csrfToken, sizeof(session.csrfToken), csrfTokenHex);
}

bool AuthService_ValidateSession(const char *cookieHeader)
{
  uint8_t token[16];
  uint32_t now = HAL_GetTick();

  if (!session.active) return false;
  if ((now - session.expiryTick) >= SESSION_INACTIVITY_TIMEOUT_MS)
  {
    memset(&session, 0, sizeof(session));
    return false;
  }
  if (!ExtractCookieToken(cookieHeader, token) ||
      !ConstantTimeEquals(token, session.sessionToken, sizeof(token)))
  {
    return false;
  }
  session.expiryTick = now;
  return true;
}

bool AuthService_ValidateStateChanging(const char *cookieHeader, const char *csrfToken)
{
  uint8_t provided[16];

  if (!AuthService_ValidateSession(cookieHeader)) return false;
  if ((csrfToken == NULL) ||
      !FromHex(csrfToken, strlen(csrfToken), provided, sizeof(provided)))
  {
    return false;
  }
  return ConstantTimeEquals(provided, session.csrfToken, sizeof(provided));
}

void AuthService_Logout(const char *cookieHeader)
{
  uint8_t token[16];
  if (ExtractCookieToken(cookieHeader, token) &&
      ConstantTimeEquals(token, session.sessionToken, sizeof(token)))
  {
    memset(&session, 0, sizeof(session));
  }
}
