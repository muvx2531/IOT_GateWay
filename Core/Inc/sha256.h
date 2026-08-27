#ifndef APP_SHA256_H
#define APP_SHA256_H

#include <stdint.h>
#include <stddef.h>

#define SHA256_DIGEST_SIZE 32U

typedef struct
{
  uint32_t state[8];
  uint64_t bitCount;
  uint8_t buffer[64];
  size_t bufferLength;
} Sha256Context;

void Sha256_Init(Sha256Context *context);
void Sha256_Update(Sha256Context *context, const uint8_t *data, size_t length);
void Sha256_Final(Sha256Context *context, uint8_t digest[SHA256_DIGEST_SIZE]);
void Sha256_Compute(const uint8_t *data, size_t length, uint8_t digest[SHA256_DIGEST_SIZE]);

#endif
