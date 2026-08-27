/* Minimal FIPS 180-4 SHA-256, self-contained (no external crypto middleware
   is vendored in this project). Used only for the Engineering login
   salted-hash fallback described in docs/phase2/05-network-http-security.md
   ("Reviewed fallback is versioned salted SHA-256..."). */
#include "sha256.h"

#include <string.h>

static const uint32_t K[64] = {
  0x428a2f98UL, 0x71374491UL, 0xb5c0fbcfUL, 0xe9b5dba5UL,
  0x3956c25bUL, 0x59f111f1UL, 0x923f82a4UL, 0xab1c5ed5UL,
  0xd807aa98UL, 0x12835b01UL, 0x243185beUL, 0x550c7dc3UL,
  0x72be5d74UL, 0x80deb1feUL, 0x9bdc06a7UL, 0xc19bf174UL,
  0xe49b69c1UL, 0xefbe4786UL, 0x0fc19dc6UL, 0x240ca1ccUL,
  0x2de92c6fUL, 0x4a7484aaUL, 0x5cb0a9dcUL, 0x76f988daUL,
  0x983e5152UL, 0xa831c66dUL, 0xb00327c8UL, 0xbf597fc7UL,
  0xc6e00bf3UL, 0xd5a79147UL, 0x06ca6351UL, 0x14292967UL,
  0x27b70a85UL, 0x2e1b2138UL, 0x4d2c6dfcUL, 0x53380d13UL,
  0x650a7354UL, 0x766a0abbUL, 0x81c2c92eUL, 0x92722c85UL,
  0xa2bfe8a1UL, 0xa81a664bUL, 0xc24b8b70UL, 0xc76c51a3UL,
  0xd192e819UL, 0xd6990624UL, 0xf40e3585UL, 0x106aa070UL,
  0x19a4c116UL, 0x1e376c08UL, 0x2748774cUL, 0x34b0bcb5UL,
  0x391c0cb3UL, 0x4ed8aa4aUL, 0x5b9cca4fUL, 0x682e6ff3UL,
  0x748f82eeUL, 0x78a5636fUL, 0x84c87814UL, 0x8cc70208UL,
  0x90befffaUL, 0xa4506cebUL, 0xbef9a3f7UL, 0xc67178f2UL
};

static uint32_t RotR(uint32_t value, uint32_t bits)
{
  return (value >> bits) | (value << (32U - bits));
}

static void Sha256_ProcessBlock(Sha256Context *context, const uint8_t block[64])
{
  uint32_t w[64];
  uint32_t a, b, c, d, e, f, g, h;
  uint32_t s0, s1, ch, maj, temp1, temp2;

  for (uint32_t i = 0U; i < 16U; ++i)
  {
    w[i] = ((uint32_t)block[i * 4U] << 24) | ((uint32_t)block[i * 4U + 1U] << 16) |
           ((uint32_t)block[i * 4U + 2U] << 8) | (uint32_t)block[i * 4U + 3U];
  }
  for (uint32_t i = 16U; i < 64U; ++i)
  {
    s0 = RotR(w[i - 15U], 7U) ^ RotR(w[i - 15U], 18U) ^ (w[i - 15U] >> 3U);
    s1 = RotR(w[i - 2U], 17U) ^ RotR(w[i - 2U], 19U) ^ (w[i - 2U] >> 10U);
    w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
  }

  a = context->state[0]; b = context->state[1]; c = context->state[2]; d = context->state[3];
  e = context->state[4]; f = context->state[5]; g = context->state[6]; h = context->state[7];

  for (uint32_t i = 0U; i < 64U; ++i)
  {
    s1 = RotR(e, 6U) ^ RotR(e, 11U) ^ RotR(e, 25U);
    ch = (e & f) ^ ((~e) & g);
    temp1 = h + s1 + ch + K[i] + w[i];
    s0 = RotR(a, 2U) ^ RotR(a, 13U) ^ RotR(a, 22U);
    maj = (a & b) ^ (a & c) ^ (b & c);
    temp2 = s0 + maj;
    h = g; g = f; f = e; e = d + temp1;
    d = c; c = b; b = a; a = temp1 + temp2;
  }

  context->state[0] += a; context->state[1] += b; context->state[2] += c; context->state[3] += d;
  context->state[4] += e; context->state[5] += f; context->state[6] += g; context->state[7] += h;
}

void Sha256_Init(Sha256Context *context)
{
  static const uint32_t initial[8] = {
    0x6a09e667UL, 0xbb67ae85UL, 0x3c6ef372UL, 0xa54ff53aUL,
    0x510e527fUL, 0x9b05688cUL, 0x1f83d9abUL, 0x5be0cd19UL
  };
  memcpy(context->state, initial, sizeof(initial));
  context->bitCount = 0U;
  context->bufferLength = 0U;
}

void Sha256_Update(Sha256Context *context, const uint8_t *data, size_t length)
{
  size_t offset = 0U;

  context->bitCount += (uint64_t)length * 8U;
  while (offset < length)
  {
    size_t take = 64U - context->bufferLength;
    if (take > (length - offset))
    {
      take = length - offset;
    }
    memcpy(&context->buffer[context->bufferLength], &data[offset], take);
    context->bufferLength += take;
    offset += take;
    if (context->bufferLength == 64U)
    {
      Sha256_ProcessBlock(context, context->buffer);
      context->bufferLength = 0U;
    }
  }
}

void Sha256_Final(Sha256Context *context, uint8_t digest[SHA256_DIGEST_SIZE])
{
  uint8_t padding[72];
  size_t paddingLength;
  uint64_t bitCount = context->bitCount;

  padding[0] = 0x80U;
  paddingLength = (context->bufferLength < 56U) ? (56U - context->bufferLength)
                                                 : (120U - context->bufferLength);
  memset(&padding[1], 0, sizeof(padding) - 1U);
  Sha256_Update(context, padding, paddingLength);

  for (uint32_t i = 0U; i < 8U; ++i)
  {
    padding[i] = (uint8_t)(bitCount >> (56U - (8U * i)));
  }
  Sha256_Update(context, padding, 8U);

  for (uint32_t i = 0U; i < 8U; ++i)
  {
    digest[i * 4U] = (uint8_t)(context->state[i] >> 24);
    digest[i * 4U + 1U] = (uint8_t)(context->state[i] >> 16);
    digest[i * 4U + 2U] = (uint8_t)(context->state[i] >> 8);
    digest[i * 4U + 3U] = (uint8_t)context->state[i];
  }
}

void Sha256_Compute(const uint8_t *data, size_t length, uint8_t digest[SHA256_DIGEST_SIZE])
{
  Sha256Context context;
  Sha256_Init(&context);
  Sha256_Update(&context, data, length);
  Sha256_Final(&context, digest);
}
