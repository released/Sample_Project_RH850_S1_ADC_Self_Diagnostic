/*_____ I N C L U D E S ____________________________________________________*/
// #include <stdio.h>
#include "r_smc_entry.h"
#include <string.h>

#include "adc_diag.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
static adc_diag_report_t g_adcDiagReport;

/*_____ D E F I N I T I O N S ______________________________________________*/
#define ADC_SG_POLL_TIMEOUT                         (0x0001FFFFUL)
#define ADC_SG1_SEF_MASK                            (1UL << 1U)
#define ADC_SG2_SEF_MASK                            (1UL << 2U)
#define ADC_SG1_ACT_MASK                            (1UL << 9U)
#define ADC_SG2_ACT_MASK                            (1UL << 10U)

#define ADC_RESULT_MASK                             (0xFFFFUL)
#define ADC_SELF_DIAG_PSEL_MASK                     (0x00000007UL)
#define ADC_SELF_DIAG_INVALID_EXPECTED              (0xFFFFU)
#define ADC_SELF_DIAG_STAB_WAIT_CYCLES              (32U)

#define ADC_DIAG_TOLERANCE                          (256U)
#define ADC_OPEN_PIN_THRESHOLD                      (64U)

#define ADC_TH_DIAG_VC_START                        (33UL)
#define ADC_TH_DIAG_VC_END                          (35UL)
#define ADC_TH_DIAG_FIRST_LEVEL                     (1UL)  /* 1/3 AnVREF */
#define ADC_TH_DIAG_SECOND_LEVEL                    (3UL)  /* 2/3 AnVREF */

#define ADC_OUT_DIAGOUT0                            (0U)
#define ADC_OUT_DIAGOUT1                            (1U)
#define ADC_OUT_DIAGOUT2                            (2U)
#define ADC_OUT_ADDIAGOUT                           (3U)
#define ADC_OUT_INVALID                             (0xFFU)

#define ADC_THACR_DIAG_MASK                         (0x00000033UL)

static const uint8_t g_diagScanChannels[ADC_DIAG_MUX_CHANNEL_COUNT] =
{
    ADC_DIAG_SCAN_CHANNEL_0,
    ADC_DIAG_SCAN_CHANNEL_1,
    ADC_DIAG_SCAN_CHANNEL_2,
    ADC_DIAG_SCAN_CHANNEL_3,
    ADC_DIAG_SCAN_CHANNEL_4
};

static const uint16_t g_diag_expected_table[8U][4U] =
{
    {ADC_SELF_DIAG_INVALID_EXPECTED, ADC_SELF_DIAG_INVALID_EXPECTED, ADC_SELF_DIAG_INVALID_EXPECTED, ADC_SELF_DIAG_INVALID_EXPECTED}, /* PSEL=0 */
    {1365U, 2048U, 2730U,    0U},   /* PSEL=1 */
    {2048U, 2730U, 1365U, 1365U},   /* PSEL=2 */
    {2730U, 1365U, 2048U, 2048U},   /* PSEL=3 */
    {ADC_SELF_DIAG_INVALID_EXPECTED, ADC_SELF_DIAG_INVALID_EXPECTED, ADC_SELF_DIAG_INVALID_EXPECTED, 2730U},   /* PSEL=4 */
    {1365U, 1365U, 1365U, 4095U},   /* PSEL=5 */
    {2048U, 2048U, 2048U, 4095U},   /* PSEL=6 */
    {2730U, 2730U, 2730U, 4095U}    /* PSEL=7 */
};

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
static void adc_diag_wait_stabilize(uint32_t cycle_count)
{
    while (cycle_count > 0U)
    {
        NOP();
        cycle_count--;
    }
}

static uint8_t adc_diag_wait_scan_end(uint32_t sef_mask, uint32_t sgact_mask)
{
    uint32_t sgstr;
    uint32_t timeout = ADC_SG_POLL_TIMEOUT;

    while (timeout > 0U)
    {
        sgstr = ADCA0.SGSTR.UINT32;
        if (((sgstr & sef_mask) != 0U) && ((sgstr & sgact_mask) == 0U))
        {
            return 1U;
        }
        timeout--;
    }

    return 0U;
}

static uint8_t adc_diag_diff_within_tolerance(uint16_t measured, uint16_t expected, uint16_t tolerance)
{
    uint16_t diff;

    if (measured >= expected)
    {
        diff = measured - expected;
    }
    else
    {
        diff = expected - measured;
    }

    return (diff <= tolerance) ? 1U : 0U;
}

static uint16_t adc_diag_get_expected(uint32_t psel, uint8_t out_index)
{
    if ((psel >= 8U) || (out_index >= 4U))
    {
        return ADC_SELF_DIAG_INVALID_EXPECTED;
    }

    return g_diag_expected_table[psel][out_index];
}

static uint8_t adc_diag_get_diagout_index_for_channel(uint8_t channel)
{
    /*
        Table 38.90 mapping:
        DIAGOUT0: CH 0,3,6,9,12,15
        DIAGOUT1: CH 1,4,7,10,13
        DIAGOUT2: CH 2,5,8,11,14
    */
    if (channel > 15U)
    {
        return ADC_OUT_INVALID;
    }

    return (uint8_t)(channel % 3U);
}

static uint32_t adc_diag_build_dgctl1_mask_from_channels(void)
{
    uint8_t i;
    uint32_t mask = 0U;

    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        if (g_diagScanChannels[i] <= 15U)
        {
            mask |= (1UL << g_diagScanChannels[i]);
        }
    }

    return mask;
}

static uint32_t adc_diag_build_pdctl1_mask_from_channels(void)
{
    uint8_t i;
    uint32_t mask = 0U;

    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        if (g_diagScanChannels[i] <= 15U)
        {
            mask |= (1UL << g_diagScanChannels[i]);
        }
    }

    return mask;
}

static uint32_t adc_diag_build_pdctl2_mask_from_channels(void)
{
    uint8_t i;
    uint32_t mask = 0U;

    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        if ((g_diagScanChannels[i] >= 16U) && (g_diagScanChannels[i] <= 35U))
        {
            mask |= (1UL << (g_diagScanChannels[i] - 16U));
        }
    }

    return mask;
}

static uint32_t adc_diag_get_th_enable_mask(uint8_t th_channel)
{
    if (th_channel <= 5U)
    {
        return (1UL << th_channel);
    }

    return 0U;
}

static uint32_t adc_diag_get_th_group_b_mask(uint8_t th_channel)
{
    if (th_channel <= 5U)
    {
        return (1UL << th_channel);
    }

    return 0U;
}

static uint8_t adc_diag_get_all_slot_mask(void)
{
    if (ADC_DIAG_MUX_CHANNEL_COUNT >= 8U)
    {
        return 0xFFU;
    }

    return (uint8_t)((1U << ADC_DIAG_MUX_CHANNEL_COUNT) - 1U);
}

static uint8_t adc_diag_run_sg1(uint16_t * const buffer, uint8_t buffer_size)
{
    MD_STATUS status;

    ADCA0.SGSEFCR1.UINT32 = 1U;
    R_Config_ADCA0_ScanGroup1_Start();
    R_Config_ADCA0_ScanGroup1_OperationOn();

    if (adc_diag_wait_scan_end(ADC_SG1_SEF_MASK, ADC_SG1_ACT_MASK) == 0U)
    {
        R_Config_ADCA0_ScanGroup1_OperationOff();
        return 0U;
    }

    status = R_Config_ADCA0_ScanGroup1_GetResult(buffer, buffer_size);
    R_Config_ADCA0_ScanGroup1_OperationOff();

    return (status == MD_OK) ? 1U : 0U;
}

void ADC_Diag_Init(void)
{
    memset(&g_adcDiagReport, 0, sizeof(g_adcDiagReport));
}

uint8_t ADC_Diag_RunAdConversionCircuit(void)
{
    uint32_t psel;
    uint16_t expected;
    uint32_t saved_adcr;
    adc_diag_ad_conv_result_t * p_result = &g_adcDiagReport.ad_conversion_circuit;

    /*
        Section 38.5.1, Diagnosis of A/D Conversion Circuit (polling implementation)
        - Step 1/2: DGON=1, wait >=500ns
        - Step 3/4/5: PSEL is configured, then DGON=1 update and wait >=500ns
          (PSEL comes from current ADCAnDGCTL0 configuration in this project)
        - Step 6: diagnosis channel is selected by VCR00 (SMC common setting)
        - Step 8/9/10: SG2 pointer/start trigger are used to run diagnosis conversion
        - Step 11: polling SGSTR instead of interrupt
        - Step 12: compare measured value with expected value
    */
    p_result->measured = ADC_SELF_DIAG_INVALID_EXPECTED;
    p_result->expected = ADC_SELF_DIAG_INVALID_EXPECTED;
    p_result->pass = 0U;
    p_result->valid = 0U;

    saved_adcr = ADCA0.ADCR.UINT32;

    /* Step 1/2: Enable diagnostic voltage circuit and wait for stabilization. */
    R_Config_ADCA0_SelfDiagnostic_VoltageCircuitOn();
    adc_diag_wait_stabilize(ADC_SELF_DIAG_STAB_WAIT_CYCLES);

    /* Step 8/9/10: Execute SG2 conversion on diagnosis channel. */
    ADCA0.SGSEFCR2.UINT32 = 1U;
    R_Config_ADCA0_ScanGroup2_Start();
    R_Config_ADCA0_ScanGroup2_OperationOn();

    /* Step 11: Poll conversion end (SEF2=1 and SGACT2=0). */
    if (adc_diag_wait_scan_end(ADC_SG2_SEF_MASK, ADC_SG2_ACT_MASK) == 0U)
    {
        R_Config_ADCA0_ScanGroup2_OperationOff();
        ADCA0.ADCR.UINT32 = saved_adcr;
        return 0U;
    }

    p_result->measured = (uint16_t)(ADCA0.DIR00 & ADC_RESULT_MASK);
    R_Config_ADCA0_ScanGroup2_OperationOff();

    psel = ADCA0.DGCTL0.UINT32 & ADC_SELF_DIAG_PSEL_MASK;
    expected = adc_diag_get_expected(psel, ADC_OUT_ADDIAGOUT);
    p_result->expected = expected;

    /* Step 12: Compare measured value against expected reference level. */
    if (expected != ADC_SELF_DIAG_INVALID_EXPECTED)
    {
        p_result->pass = adc_diag_diff_within_tolerance(p_result->measured, expected, ADC_DIAG_TOLERANCE);
        p_result->valid = 1U;
    }

    ADCA0.ADCR.UINT32 = saved_adcr;
    return p_result->pass;
}

uint8_t ADC_Diag_RunChannelMultiplexer(void)
{
    uint8_t i;
    uint16_t sg1_buffer[ADC_DIAG_MUX_CHANNEL_COUNT];
    uint32_t saved_adcr;
    uint32_t saved_dgctl0;
    uint32_t saved_dgctl1;
    uint32_t psel;
    uint32_t dgctl1_diag_mask;
    adc_diag_mux_result_t * p_result = &g_adcDiagReport.channel_multiplexer;

    /*
        Section 38.5.2, Diagnosis of Channel Multiplexer (polling implementation)
        - Step 1/2: DGON=1, wait >=500ns
        - Step 3/4/5: Set PSEL and update DGON, then wait >=500ns
        - Step 6: Use multiple physical channels (configured SG1 channel set)
        - Step 7/8: SG1 start/end pointers are pre-configured by SMC
        - Step 9: Route selected channels to DIAGOUT path via DGCTL1.CDG
        - Step 10/11: Trigger SG1 and poll completion
        - Step 12: Compare each channel with expected DIAGOUT level
    */
    memset(sg1_buffer, 0, sizeof(sg1_buffer));
    memset(p_result, 0, sizeof(*p_result));

    saved_adcr = ADCA0.ADCR.UINT32;
    saved_dgctl0 = ADCA0.DGCTL0.UINT32;
    saved_dgctl1 = ADCA0.DGCTL1.UINT32;
    dgctl1_diag_mask = adc_diag_build_dgctl1_mask_from_channels();

    /* Step 1/2: Enable diagnostic voltage circuit and wait. */
    R_Config_ADCA0_SelfDiagnostic_VoltageCircuitOn();
    adc_diag_wait_stabilize(ADC_SELF_DIAG_STAB_WAIT_CYCLES);

    /* Step 3/4/5: Set PSEL, update level by DGON and wait. */
    psel = 1U;
    ADCA0.DGCTL0.UINT32 = (saved_dgctl0 & ~ADC_SELF_DIAG_PSEL_MASK) | psel;
    R_Config_ADCA0_SelfDiagnostic_VoltageCircuitOn();
    adc_diag_wait_stabilize(ADC_SELF_DIAG_STAB_WAIT_CYCLES);

    /* Step 9: Connect configured SG1 channels to DIAGOUT path via DGCTL1.CDG bits. */
    ADCA0.DGCTL1.UINT32 = saved_dgctl1 | dgctl1_diag_mask;

    /* Step 10/11: Trigger SG1 and poll completion. */
    if (adc_diag_run_sg1(sg1_buffer, ADC_DIAG_MUX_CHANNEL_COUNT) == 0U)
    {
        ADCA0.DGCTL1.UINT32 = saved_dgctl1;
        ADCA0.DGCTL0.UINT32 = saved_dgctl0;
        ADCA0.ADCR.UINT32 = saved_adcr;
        return 0U;
    }

    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        uint8_t diagout_index = adc_diag_get_diagout_index_for_channel(g_diagScanChannels[i]);

        p_result->measured[i] = sg1_buffer[i];
        p_result->expected[i] = adc_diag_get_expected(psel, diagout_index);
        /* Step 12: Channel-by-channel expected value comparison. */
        if (adc_diag_diff_within_tolerance(p_result->measured[i], p_result->expected[i], ADC_DIAG_TOLERANCE) != 0U)
        {
            p_result->pass_mask |= (uint8_t)(1U << i);
        }
    }

    p_result->overall_pass = (p_result->pass_mask == adc_diag_get_all_slot_mask()) ? 1U : 0U;
    p_result->valid = 1U;

    ADCA0.DGCTL1.UINT32 = saved_dgctl1;
    ADCA0.DGCTL0.UINT32 = saved_dgctl0;
    ADCA0.ADCR.UINT32 = saved_adcr;

    return p_result->overall_pass;
}

uint8_t ADC_Diag_RunOpenPins(uint8_t repeat_count)
{
    uint8_t i;
    uint8_t loop;
    uint16_t sg1_buffer[ADC_DIAG_MUX_CHANNEL_COUNT];
    uint32_t saved_dgctl1;
    uint32_t saved_pdctl1;
    uint32_t saved_pdctl2;
    uint32_t dgctl1_diag_mask;
    uint32_t pdctl1_mask;
    uint32_t pdctl2_mask;
    adc_diag_open_pin_result_t * p_result = &g_adcDiagReport.open_pins;

    /*
        Section 38.5.3, Diagnosis of Open Pins
        - Step 1: Enable pull-down resistor on target analog pins
        - Step 2: Trigger scan group conversion
        - Step 3: Repeat conversion multiple times on same channels
        - Step 4: Monitor result trend; if value drops near 0V, treat as open
    */
    memset(sg1_buffer, 0, sizeof(sg1_buffer));
    memset(p_result, 0, sizeof(*p_result));

    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        p_result->min_value[i] = ADC_SELF_DIAG_INVALID_EXPECTED;
    }

    saved_dgctl1 = ADCA0.DGCTL1.UINT32;
    saved_pdctl1 = ADCA0.PDCTL1.UINT32;
    saved_pdctl2 = ADCA0.PDCTL2.UINT32;
    dgctl1_diag_mask = adc_diag_build_dgctl1_mask_from_channels();
    pdctl1_mask = adc_diag_build_pdctl1_mask_from_channels();
    pdctl2_mask = adc_diag_build_pdctl2_mask_from_channels();

    /* Step 1: Ensure normal input path + enable pull-down on configured channels. */
    ADCA0.DGCTL1.UINT32 = saved_dgctl1 & ~dgctl1_diag_mask;
    ADCA0.PDCTL1.UINT32 = saved_pdctl1 | pdctl1_mask;
    ADCA0.PDCTL2.UINT32 = saved_pdctl2 | pdctl2_mask;

    if (repeat_count == 0U)
    {
        repeat_count = ADC_DIAG_OPEN_DEFAULT_REPEAT_COUNT;
    }

    for (loop = 0U; loop < repeat_count; loop++)
    {
        /* Step 2/3: Repeated SG1 conversion on same channels. */
        if (adc_diag_run_sg1(sg1_buffer, ADC_DIAG_MUX_CHANNEL_COUNT) == 0U)
        {
            ADCA0.PDCTL2.UINT32 = saved_pdctl2;
            ADCA0.PDCTL1.UINT32 = saved_pdctl1;
            ADCA0.DGCTL1.UINT32 = saved_dgctl1;
            return 0U;
        }

        for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
        {
            if (sg1_buffer[i] < p_result->min_value[i])
            {
                p_result->min_value[i] = sg1_buffer[i];
            }
        }
    }

    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        /* Step 4: Near-0V threshold check for open-pin detection. */
        if (p_result->min_value[i] <= ADC_OPEN_PIN_THRESHOLD)
        {
            p_result->open_mask |= (uint8_t)(1U << i);
        }
    }

    p_result->overall_pass = (p_result->open_mask == 0U) ? 1U : 0U;
    p_result->valid = 1U;

    ADCA0.PDCTL2.UINT32 = saved_pdctl2;
    ADCA0.PDCTL1.UINT32 = saved_pdctl1;
    ADCA0.DGCTL1.UINT32 = saved_dgctl1;

    return p_result->overall_pass;
}

uint8_t ADC_Diag_RunTHCircuit(void)
{
    uint16_t sg1_buffer[3];
    uint32_t saved_adcr;
    uint32_t saved_dgctl0;
    uint32_t saved_dgctl1;
    uint32_t saved_vcr33;
    uint32_t saved_vcr34;
    uint32_t saved_vcr35;
    uint32_t saved_sgvcsp1;
    uint32_t saved_sgvcep1;
    uint32_t saved_thacr;
    uint32_t saved_ther;
    uint32_t saved_thgsr;
    uint32_t temp_thacr;
    uint32_t th_dgctl1_mask;
    uint32_t th_enable_mask;
    uint32_t th_group_b_mask;
    uint8_t th_diagout_index;
    adc_diag_th_result_t * p_result = &g_adcDiagReport.th_circuit;

    /*
        Section 38.5.4.1, Diagnosis of T&H Circuit
        - Step 1/2: DGON=1 and wait
        - Step 3/4/5: Set PSEL=1/3VREF, update DGON and wait
        - Step 6: DGCTL1.CDGx=1 (DIAGOUT route for selected channel)
        - Step 7/8/9: VCR33~35 set to selected channel, CNVCLS=normal/normal/hold
        - Step 10/11/12: TH group A/THx routing and enable
        - Step 13/14: SG1 pointer range = VCR33..VCR35
        - Step 15: Change PSEL to 2/3VREF
        - Step 16/17: Start T&H sampling and wait
        - Step 18/19: Start SG1 and read 3 results
        - 38.5.4.2 mechanism check: first=A, second=B, third(hold)=A
    */
    memset(sg1_buffer, 0, sizeof(sg1_buffer));
    memset(p_result, 0, sizeof(*p_result));

    saved_adcr = ADCA0.ADCR.UINT32;
    saved_dgctl0 = ADCA0.DGCTL0.UINT32;
    saved_dgctl1 = ADCA0.DGCTL1.UINT32;
    saved_vcr33 = ADCA0.VCR33.UINT32;
    saved_vcr34 = ADCA0.VCR34.UINT32;
    saved_vcr35 = ADCA0.VCR35.UINT32;
    saved_sgvcsp1 = ADCA0.SGVCSP1.UINT32;
    saved_sgvcep1 = ADCA0.SGVCEP1.UINT32;
    saved_thacr = ADCA0.THACR.UINT32;
    saved_ther = ADCA0.THER.UINT32;
    saved_thgsr = ADCA0.THGSR.UINT32;
    th_dgctl1_mask = (ADC_DIAG_TH_TARGET_CHANNEL <= 15U) ? (1UL << ADC_DIAG_TH_TARGET_CHANNEL) : 0U;
    th_enable_mask = adc_diag_get_th_enable_mask(ADC_DIAG_TH_TARGET_CHANNEL);
    th_group_b_mask = adc_diag_get_th_group_b_mask(ADC_DIAG_TH_TARGET_CHANNEL);
    th_diagout_index = adc_diag_get_diagout_index_for_channel(ADC_DIAG_TH_TARGET_CHANNEL);

    if ((ADC_DIAG_TH_TARGET_CHANNEL > 5U) || (th_dgctl1_mask == 0U) || (th_enable_mask == 0U) || (th_diagout_index == ADC_OUT_INVALID))
    {
        return 0U;
    }

    /* Step 1/2: Enable diagnosis voltage circuit and wait. */
    R_Config_ADCA0_SelfDiagnostic_VoltageCircuitOn();
    adc_diag_wait_stabilize(ADC_SELF_DIAG_STAB_WAIT_CYCLES);

    /* Step 3/4/5: Set PSEL to 1/3VREF, update and wait. */
    ADCA0.DGCTL0.UINT32 = (saved_dgctl0 & ~ADC_SELF_DIAG_PSEL_MASK) | ADC_TH_DIAG_FIRST_LEVEL;
    R_Config_ADCA0_SelfDiagnostic_VoltageCircuitOn();
    adc_diag_wait_stabilize(ADC_SELF_DIAG_STAB_WAIT_CYCLES);

    /* Step 6: Route selected channel to DIAGOUT. */
    ADCA0.DGCTL1.UINT32 = saved_dgctl1 | th_dgctl1_mask;

    /* Step 7/8/9: Configure VCR33~35 = selected channel, CNVCLS = normal/normal/hold. */
    ADCA0.VCR33.UINT32 = _ADC_MPX_DISABLE | _ADC_SELF_DIAG_NORMAL | _ADC_VIRTUAL_CHANNEL_END_INT_DISABLE |
                         _ADC_LIMIT_TABLE_SELECT_NONE | (uint32_t)ADC_DIAG_TH_TARGET_CHANNEL;
    ADCA0.VCR34.UINT32 = _ADC_MPX_DISABLE | _ADC_SELF_DIAG_NORMAL | _ADC_VIRTUAL_CHANNEL_END_INT_DISABLE |
                         _ADC_LIMIT_TABLE_SELECT_NONE | (uint32_t)ADC_DIAG_TH_TARGET_CHANNEL;
    ADCA0.VCR35.UINT32 = _ADC_MPX_DISABLE | _ADC_SELF_DIAG_HOLD_VALUE | _ADC_VIRTUAL_CHANNEL_END_INT_DISABLE |
                         _ADC_LIMIT_TABLE_SELECT_NONE | (uint32_t)ADC_DIAG_TH_TARGET_CHANNEL;

    /* Step 10/11/12: THx belongs to group A, SG1 trigger path enabled. */
    temp_thacr = saved_thacr;
    temp_thacr &= ~ADC_THACR_DIAG_MASK;
    temp_thacr |= (_ADC_TH_GRPA_SELF_DIAG_PROCEED_ENABLE | _ADC_TH_GRPA_START_TRIGGER_USED | _ADC_TH_GRPA_SELECT_SG1);
    ADCA0.THACR.UINT32 = temp_thacr;
    ADCA0.THER.UINT32 = saved_ther | th_enable_mask;
    ADCA0.THGSR.UINT32 = saved_thgsr & ~th_group_b_mask;

    /* Step 13/14: SG1 range uses VCR33..VCR35. */
    ADCA0.SGVCSP1.UINT32 = ADC_TH_DIAG_VC_START;
    ADCA0.SGVCEP1.UINT32 = ADC_TH_DIAG_VC_END;

    /* Step 15/16/17: Change to 2/3VREF, start sampling, then wait. */
    ADCA0.DGCTL0.UINT32 = (ADCA0.DGCTL0.UINT32 & ~ADC_SELF_DIAG_PSEL_MASK) | ADC_TH_DIAG_SECOND_LEVEL;
    ADCA0.THSMPSTCR.UINT32 = _ADC_TH_SAMPLING_START;
    adc_diag_wait_stabilize(ADC_SELF_DIAG_STAB_WAIT_CYCLES);

    /* Step 18/19: Start SG1 and fetch DIR33..DIR35 (via SG1 result helper). */
    if (adc_diag_run_sg1(sg1_buffer, 3U) == 0U)
    {
        ADCA0.THGSR.UINT32 = saved_thgsr;
        ADCA0.THER.UINT32 = saved_ther;
        ADCA0.THACR.UINT32 = saved_thacr;
        ADCA0.SGVCEP1.UINT32 = saved_sgvcep1;
        ADCA0.SGVCSP1.UINT32 = saved_sgvcsp1;
        ADCA0.VCR35.UINT32 = saved_vcr35;
        ADCA0.VCR34.UINT32 = saved_vcr34;
        ADCA0.VCR33.UINT32 = saved_vcr33;
        ADCA0.DGCTL1.UINT32 = saved_dgctl1;
        ADCA0.DGCTL0.UINT32 = saved_dgctl0;
        ADCA0.ADCR.UINT32 = saved_adcr;
        return 0U;
    }

    p_result->first_normal = sg1_buffer[0];
    p_result->second_normal = sg1_buffer[1];
    p_result->hold_value = sg1_buffer[2];
    p_result->expected_a = adc_diag_get_expected(ADC_TH_DIAG_FIRST_LEVEL, th_diagout_index);
    p_result->expected_b = adc_diag_get_expected(ADC_TH_DIAG_SECOND_LEVEL, th_diagout_index);

    /* 38.5.4.2 expected sequence: first=A, second=B, hold=A. */
    p_result->pass = 1U;
    p_result->pass &= adc_diag_diff_within_tolerance(p_result->first_normal, p_result->expected_a, ADC_DIAG_TOLERANCE);
    p_result->pass &= adc_diag_diff_within_tolerance(p_result->second_normal, p_result->expected_b, ADC_DIAG_TOLERANCE);
    p_result->pass &= adc_diag_diff_within_tolerance(p_result->hold_value, p_result->expected_a, ADC_DIAG_TOLERANCE);
    p_result->valid = 1U;

    ADCA0.THGSR.UINT32 = saved_thgsr;
    ADCA0.THER.UINT32 = saved_ther;
    ADCA0.THACR.UINT32 = saved_thacr;
    ADCA0.SGVCEP1.UINT32 = saved_sgvcep1;
    ADCA0.SGVCSP1.UINT32 = saved_sgvcsp1;
    ADCA0.VCR35.UINT32 = saved_vcr35;
    ADCA0.VCR34.UINT32 = saved_vcr34;
    ADCA0.VCR33.UINT32 = saved_vcr33;
    ADCA0.DGCTL1.UINT32 = saved_dgctl1;
    ADCA0.DGCTL0.UINT32 = saved_dgctl0;
    ADCA0.ADCR.UINT32 = saved_adcr;

    return p_result->pass;
}

uint8_t ADC_Diag_GetScanChannel(uint8_t index)
{
    if (index >= ADC_DIAG_MUX_CHANNEL_COUNT)
    {
        return 0xFFU;
    }

    return g_diagScanChannels[index];
}

void ADC_Diag_RunAll(void)
{
    (void)ADC_Diag_RunAdConversionCircuit();
    (void)ADC_Diag_RunChannelMultiplexer();
    (void)ADC_Diag_RunOpenPins(ADC_DIAG_OPEN_DEFAULT_REPEAT_COUNT);
    (void)ADC_Diag_RunTHCircuit();
}

const adc_diag_report_t* ADC_Diag_GetReport(void)
{
    return &g_adcDiagReport;
}


