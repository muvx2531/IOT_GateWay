#ifndef AUTH_SERVICE_H
#define AUTH_SERVICE_H

#include "stm32f4xx_hal.h"

#include <stdbool.h>
#include <stdint.h>

/* Minimal Engineering login: one static session, salted-SHA-256 password
   verifier (the "reviewed fallback" in docs/phase2/05-network-http-security.md
   -- PBKDF2 and the persistent Engineering Credential record at W25Q32
   0x020000 are not implemented yet; the verifier below is a compile-time
   placeholder and MUST move to that persistent record before production). */

#define AUTH_TOKEN_HEX_LEN 32U /* 16 raw bytes hex-encoded */

typedef enum
{
  AUTH_LOGIN_OK = 0,
  AUTH_LOGIN_BAD_PASSWORD,
  AUTH_LOGIN_BUSY,
  AUTH_LOGIN_RATE_LIMITED,
  AUTH_LOGIN_RNG_FAILURE
} AuthLoginStatus;

void AuthService_Init(RNG_HandleTypeDef *rng);

/* On AUTH_LOGIN_OK, sessionTokenHex/csrfTokenHex (each >= AUTH_TOKEN_HEX_LEN+1
   bytes) receive null-terminated lowercase hex tokens. */
AuthLoginStatus AuthService_Login(const char *password, char *sessionTokenHex,
                                  char *csrfTokenHex);

/* Looks for "session=<hex>" inside a raw Cookie header value. Refreshes the
   60-minute inactivity deadline on success. */
bool AuthService_ValidateSession(const char *cookieHeader);

/* Returns the active session's CSRF token (>= AUTH_TOKEN_HEX_LEN+1 bytes) --
   only call after AuthService_ValidateSession() succeeded for the SAME
   cookie, so a page refresh can recover its CSRF token without re-login. */
void AuthService_GetCsrfHex(char *csrfTokenHex);

/* Session valid AND csrfToken matches the active session's CSRF token --
   required before any state-changing Engineering request. */
bool AuthService_ValidateStateChanging(const char *cookieHeader, const char *csrfToken);

void AuthService_Logout(const char *cookieHeader);

#endif
