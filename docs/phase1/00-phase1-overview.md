# Phase 1 Overview

## Purpose

Phase 1 defines the architecture baseline for the Master Weather Gateway before implementation begins.

## Goals

- Confirm system scope and operating environment
- Define module boundaries and ownership rules
- Establish the runtime structure for STM32F407 / FreeRTOS / CycloneTCP
- Define how weather data, node state, and historical logs flow through the system
- Define public concurrent read-only access and single-session engineering access
- Establish the OTA architecture baseline
- Incorporate board-specific support for RTC timekeeping, PE1 status LED, isolated PLC outputs, and isolated sensor power control
- Establish the storage split between STM32F407 internal Flash for firmware and W25Q32 for mutable configuration, credentials, metadata, and logs
- Identify remaining open issues for later detailed design

## Phase 1 Deliverables

- System architecture summary
- Runtime skeleton
- Data ownership model
- Interface and communication summary
- Implementation roadmap

## Out of Scope for Phase 1

- Source code
- Byte-level LoRa protocol details
- Exact flash addresses and record layouts
- FreeRTOS numeric priorities
- UI styling and HTML implementation
- Detailed bootloader implementation
