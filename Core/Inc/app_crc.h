#ifndef APP_CRC_H
#define APP_CRC_H

#include <stdint.h>

/* CRC-32/ISO-HDLC, identical algorithm to the bootloader's BootCrc32 family
   (Bootloader_IOT_Gateway/Core/Src/boot_crc.c) -- image and manifest CRCs
   must match byte-for-byte between the two projects. */
uint32_t AppCrc32Start(void);
uint32_t AppCrc32Update(uint32_t crc, const uint8_t *data, uint32_t length);
uint32_t AppCrc32Finish(uint32_t crc);
uint32_t AppCrc32(const uint8_t *data, uint32_t length);

#endif
