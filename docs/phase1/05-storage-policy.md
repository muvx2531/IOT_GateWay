# Storage Policy

## Storage Boundary

Version 1 uses a clean split between code storage and mutable data storage.

## Internal Flash

STM32F407 internal Flash is reserved for:

- bootloader
- application firmware image

Internal Flash is not part of the normal runtime configuration path.

## External Flash

W25Q32 external Flash stores:

- mutable configuration
- engineering access data / credentials
- historical logs
- OTA staging data
- OTA metadata
- cached runtime data when required

## Storage Policy Rules

- Store all mutable configuration and engineering credentials in W25Q32
- Keep STM32F407 internal Flash for bootloader and application firmware only
- Do not use internal Flash for normal runtime configuration storage
- Treat W25Q32 as the primary persistent data store for Version 1

## Credential Policy

- Plaintext engineering password storage should be avoided
- The final credential representation and authentication method are defined in the Phase 1 authentication/interface design
- Storing credentials on W25Q32 does not make them secure against physical extraction

## Notes

- Bootloader installation result records are owned by the bootloader, but they are still stored in W25Q32
- Exact flash addresses and record layouts are intentionally left for the detailed design phase
