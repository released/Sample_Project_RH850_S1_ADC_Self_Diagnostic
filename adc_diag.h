#ifndef __ADC_DIAG_H__
#define __ADC_DIAG_H__

/*_____ I N C L U D E S ____________________________________________________*/
#include "r_smc_entry.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
/*
    User-configurable channel mapping for SG1-based diagnostics.
    Keep the order aligned with SG1 result buffer order.
    This sample uses 5 SG1 channels (fixed slot count).
*/
#define ADC_DIAG_SCAN_SLOT_COUNT                  (5U)
#define ADC_DIAG_SCAN_CHANNEL_0                   (11U)
#define ADC_DIAG_SCAN_CHANNEL_1                   (12U)
#define ADC_DIAG_SCAN_CHANNEL_2                   (13U)
#define ADC_DIAG_SCAN_CHANNEL_3                   (14U)
#define ADC_DIAG_SCAN_CHANNEL_4                   (15U)

/*
    Section 38.5.4 T&H diagnosis target channel.
    Valid range: ADCA0I0 ~ ADCA0I5.
*/
#define ADC_DIAG_TH_TARGET_CHANNEL                (0U)

#define ADC_DIAG_MUX_CHANNEL_COUNT                (ADC_DIAG_SCAN_SLOT_COUNT)
#define ADC_DIAG_OPEN_DEFAULT_REPEAT_COUNT        (8U)

typedef struct st_adc_diag_ad_conv_result
{
    uint16_t measured;
    uint16_t expected;
    uint8_t pass;
    uint8_t valid;
} adc_diag_ad_conv_result_t;

typedef struct st_adc_diag_mux_result
{
    uint16_t measured[ADC_DIAG_MUX_CHANNEL_COUNT];
    uint16_t expected[ADC_DIAG_MUX_CHANNEL_COUNT];
    uint8_t pass_mask;
    uint8_t overall_pass;
    uint8_t valid;
} adc_diag_mux_result_t;

typedef struct st_adc_diag_open_pin_result
{
    uint16_t min_value[ADC_DIAG_MUX_CHANNEL_COUNT];
    uint8_t open_mask;
    uint8_t overall_pass;
    uint8_t valid;
} adc_diag_open_pin_result_t;

typedef struct st_adc_diag_th_result
{
    uint16_t first_normal;
    uint16_t second_normal;
    uint16_t hold_value;
    uint16_t expected_a;
    uint16_t expected_b;
    uint8_t pass;
    uint8_t valid;
} adc_diag_th_result_t;

typedef struct st_adc_diag_report
{
    adc_diag_ad_conv_result_t ad_conversion_circuit;   /* Section 38.5.1 */
    adc_diag_mux_result_t channel_multiplexer;         /* Section 38.5.2 */
    adc_diag_open_pin_result_t open_pins;              /* Section 38.5.3 */
    adc_diag_th_result_t th_circuit;                   /* Section 38.5.4 */
} adc_diag_report_t;

/*  
	template
	typedef struct _peripheral_manager_t
	{
		uint16_t* pu16Far;
		uint8_t u8Cmd;
		uint8_t au8Buf[33];
		uint8_t u8RecCnt;
		uint8_t bByPass;
	}PERIPHERAL_MANAGER_T;

	volatile PERIPHERAL_MANAGER_T g_PeripheralManager = 
	{
		.pu16Far = NULL,	//.pu16Far = 0	
		.u8Cmd = 0,
		.au8Buf = {0},		//.au8Buf = {100U, 200U},
		.u8RecCnt = 0,
		.bByPass = FALSE,
	};
	extern volatile PERIPHERAL_MANAGER_T g_PeripheralManager;
	
	/////////////////////////////////////////////////////////////
	
*/


/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
void ADC_Diag_Init(void);
uint8_t ADC_Diag_RunAdConversionCircuit(void);
uint8_t ADC_Diag_RunChannelMultiplexer(void);
uint8_t ADC_Diag_RunOpenPins(uint8_t repeat_count);
uint8_t ADC_Diag_RunTHCircuit(void);
void ADC_Diag_RunAll(void);
const adc_diag_report_t* ADC_Diag_GetReport(void);
uint8_t ADC_Diag_GetScanChannel(uint8_t index);

#endif //__ADC_DIAG_H__
