#include "app_crc.h"

uint32_t AppCrc32Start(void)
{
  return 0xFFFFFFFFUL;
}

uint32_t AppCrc32Update(uint32_t crc, const uint8_t *data, uint32_t length)
{
  for (uint32_t index = 0U; index < length; ++index)
  {
    crc ^= data[index];
    for (uint8_t bit = 0U; bit < 8U; ++bit)
    {
      crc = (crc & 1U) != 0U ? (crc >> 1) ^ 0xEDB88320UL : crc >> 1;
    }
  }
  return crc;
}

uint32_t AppCrc32Finish(uint32_t crc)
{
  return crc ^ 0xFFFFFFFFUL;
}

uint32_t AppCrc32(const uint8_t *data, uint32_t length)
{
  return AppCrc32Finish(AppCrc32Update(AppCrc32Start(), data, length));
}
