# Phase 1 Roadmap

## Phase Order

1. Finalize system architecture
2. Define runtime blocks and ownership
3. Define data/state model
4. Define public JSON semantics and engineering access boundaries
5. Define LoRa and RS-485 communication behavior at a conceptual level
6. Define RTC, status LED, isolated I/O, and debug UART usage
7. Define W25Q32 usage for logging, configuration, credentials, and OTA staging
8. Define watchdog and recovery policies
9. Produce the detailed implementation plan

## What Phase 1 Must Not Do

- No source code
- No byte-level protocol encoding
- No final flash addresses
- No FreeRTOS numeric priority assignment
- No queue or mutex implementation details
- No detailed UI implementation

## Expected Exit Criteria

- Architecture boundaries are stable
- Major ownership conflicts are resolved
- Runtime blocks are clear
- Public JSON and engineering access concepts are aligned
- OTA recovery model is coherent
- Remaining detailed design work is identified
