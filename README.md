# Sample_Project_RH850_S1_ADC_Self_Diagnostic

update @ 2026/04/16

## 1. Project Summary

Base board: `Y-BLDC-SK-RH850F1KM-S1-V2`

This sample demonstrates:

- `TAUJ0_0`: 1 ms periodic interrupt
- `UART (RLIN3)`: TX=`P10_10`, RX=`P10_9`
- `LED`: `P0_14` and `P8_5` toggled every 1000 ms
- `ADCA0` polling conversion and ADCA self-diagnostic

## 2. Runtime Behavior

- Power-on: run full ADC diagnostic once (`ADC_Diag_RunAll()`) before app periodic loop.
- Every `50 ms`: run
1. `ADC_Diag_RunAdConversionCircuit()` (Section 38.5.1)
2. `adc_read()` (SG1 normal channel read)
- UART manual diagnostic command:
1. `1`: A/D conversion circuit (38.5.1)
2. `2`: channel multiplexer (38.5.2)
3. `3`: open pins (38.5.3)
4. `4`: T&H circuit (38.5.4)
5. `5`: run all diagnostics

## 3. Four Diagnostic Items Overview

- `ADC_Diag_RunAdConversionCircuit()`: Section 38.5.1 Diagnosis of A/D Conversion Circuit
- `ADC_Diag_RunChannelMultiplexer()`: Section 38.5.2 Diagnosis of Channel Multiplexer
- `ADC_Diag_RunOpenPins()`: Section 38.5.3 Diagnosis of Open Pins
- `ADC_Diag_RunTHCircuit()`: Section 38.5.4 Diagnosis of T&H Circuit

All items are implemented in polling mode (no ADIE interrupt dependency), with timeout protection.

## 4. Channel Mapping Used in This Sample

Current default diagnostic channel settings (`adc_diag.h`):

- SG1 diagnostic slots:
1. `ADC_DIAG_SCAN_CHANNEL_0 = 11` (`ADCA0I11`)
2. `ADC_DIAG_SCAN_CHANNEL_1 = 12` (`ADCA0I12`)
3. `ADC_DIAG_SCAN_CHANNEL_2 = 13` (`ADCA0I13`)
4. `ADC_DIAG_SCAN_CHANNEL_3 = 14` (`ADCA0I14`)
5. `ADC_DIAG_SCAN_CHANNEL_4 = 15` (`ADCA0I15`)
- T&H diagnostic target:
1. `ADC_DIAG_TH_TARGET_CHANNEL = 0` (`ADCA0I0`)

Default board pin mapping for SG1 diagnostic channels:

- `CH11 / AP0_11 / ADCA0I11`
- `CH12 / AP0_12 / ADCA0I12`
- `CH13 / AP0_13 / ADCA0I13`
- `CH14 / AP0_14 / ADCA0I14`
- `CH15 / AP0_15 / ADCA0I15`

Per diagnostic item, the effective channels are:

- Section 38.5.1 A/D conversion circuit:
1. Internal diagnosis channel via `SG2`/`VCR00` (`ADDIAGOUT`, not external ANI pin)
- Section 38.5.2 Channel multiplexer:
1. Uses configured SG1 channels (`ADCA0I11~ADCA0I15` by default)
- Section 38.5.3 Open pins:
1. Uses configured SG1 channels (`ADCA0I11~ADCA0I15` by default), with pull-down enabled during diagnosis
- Section 38.5.4 T&H circuit:
1. Uses `ADC_DIAG_TH_TARGET_CHANNEL` (`ADCA0I0` by default), through `VCR33~VCR35`

## 5. Diagnostic Flow and Mermaid

### 4.1 Section 38.5.1 A/D Conversion Circuit

```mermaid
flowchart TD
    A[DGON ON] --> B[Wait >= 500ns]
    B --> C[Clear SG2 end flag]
    C --> D[Start SG2 conversion]
    D --> E{SEF2=1 and SGACT2=0?}
    E -->|No| F{Timeout?}
    F -->|No| E
    F -->|Yes| G[Fail: timeout]
    E -->|Yes| H[Read DIR00]
    H --> I[Get expected from PSEL]
    I --> J{Within tolerance?}
    J -->|Yes| K[Pass]
    J -->|No| L[Fail]
```

### 4.2 Section 38.5.2 Channel Multiplexer

```mermaid
flowchart TD
    A[DGON ON] --> B[Wait >= 500ns]
    B --> C[Set PSEL and update DGON]
    C --> D[Wait >= 500ns]
    D --> E[Set DGCTL1.CDG for configured SG1 channels]
    E --> F[Start SG1 conversion]
    F --> G{SG1 complete?}
    G -->|No| H{Timeout?}
    H -->|No| G
    H -->|Yes| I[Fail: timeout]
    G -->|Yes| J[Read SG1 result buffer]
    J --> K[Compare each channel with expected DIAGOUT level]
    K --> L{All channels pass?}
    L -->|Yes| M[Pass]
    L -->|No| N[Fail]
```

### 4.3 Section 38.5.3 Open Pins

```mermaid
flowchart TD
    A[Enable pull-down on configured channels] --> B[Repeat N times SG1 conversion]
    B --> C[Track min value per channel]
    C --> D[Disable pull-down and restore registers]
    D --> E[Check min value near 0V threshold]
    E --> F{Any channel flagged open?}
    F -->|No| G[Pass]
    F -->|Yes| H[Fail: open detected]
```

### 4.4 Section 38.5.4 T&H Circuit

```mermaid
flowchart TD
    A[DGON ON and wait] --> B[Set PSEL to A level 1/3VREF]
    B --> C[Route target channel to DIAGOUT path]
    C --> D[Configure VCR33~35 as normal/normal/hold]
    D --> E[Configure TH group and enable target THx]
    E --> F[Set SG1 pointer VCR33..VCR35]
    F --> G[Set PSEL to B level 2/3VREF]
    G --> H[Start T&H sampling and wait]
    H --> I[Start SG1 and read 3 results]
    I --> J[Check sequence: first=A second=B hold=A]
    J --> K{All checks pass?}
    K -->|Yes| L[Pass]
    K -->|No| M[Fail]
```

## 6. User-Configurable Points

Main settings are in `adc_diag.h`:

- SG1 diagnostic channel slots:
1. `ADC_DIAG_SCAN_CHANNEL_0`
2. `ADC_DIAG_SCAN_CHANNEL_1`
3. `ADC_DIAG_SCAN_CHANNEL_2`
4. `ADC_DIAG_SCAN_CHANNEL_3`
5. `ADC_DIAG_SCAN_CHANNEL_4`
- T&H target channel:
1. `ADC_DIAG_TH_TARGET_CHANNEL` (`ADCA0I0 ~ ADCA0I5`)
- Open-pin repeat count:
1. `ADC_DIAG_OPEN_DEFAULT_REPEAT_COUNT`
- Tolerance / threshold:
1. `ADC_DIAG_TOLERANCE` (in `adc_diag.c`)
2. `ADC_OPEN_PIN_THRESHOLD` (in `adc_diag.c`)

## 7. Pass/Fail Meaning

- `pass`: diagnostic procedure completed and measured value(s) meet expected criteria.
- `fail`: timeout or expected criteria mismatch.
- `valid`: result data is valid and can be used for judgment.

## 8. Reference

- ADCA configuration source: `src/smc_gen/Config_ADCA0/Config_ADCA0.c`
- HW manual chapter:
1. Section 38.5.1
2. Section 38.5.2
3. Section 38.5.3
4. Section 38.5.4

## 9. Example Log

![image](https://github.com/released/Sample_Project_RH850_S1_ADC_Self_Diagnostic/blob/main/log.jpg)


