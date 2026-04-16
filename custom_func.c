/*_____ I N C L U D E S ____________________________________________________*/
// #include <stdio.h>
#include <string.h>
#include "r_smc_entry.h"

#include "misc_config.h"
#include "custom_func.h"
#include "adc_diag.h"
#include "retarget.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

volatile struct flag_32bit flag_PROJ_CTL;
#define FLAG_PROJ_TIMER_PERIOD_1000MS                 	(flag_PROJ_CTL.bit0)
#define FLAG_PROJ_TIMER_PERIOD_SPECIFIC           	    (flag_PROJ_CTL.bit1)
#define FLAG_PROJ_REVERSE2                 	        	(flag_PROJ_CTL.bit2)
#define FLAG_PROJ_REVERSE3                    		    (flag_PROJ_CTL.bit3)
#define FLAG_PROJ_REVERSE4                              (flag_PROJ_CTL.bit4)
#define FLAG_PROJ_REVERSE5                              (flag_PROJ_CTL.bit5)
#define FLAG_PROJ_REVERSE6                              (flag_PROJ_CTL.bit6)
#define FLAG_PROJ_REVERSE7                              (flag_PROJ_CTL.bit7)


#define FLAG_PROJ_TRIG_1                                (flag_PROJ_CTL.bit8)
#define FLAG_PROJ_TRIG_2                                (flag_PROJ_CTL.bit9)
#define FLAG_PROJ_TRIG_3                                (flag_PROJ_CTL.bit10)
#define FLAG_PROJ_TRIG_4                                (flag_PROJ_CTL.bit11)
#define FLAG_PROJ_TRIG_5                                (flag_PROJ_CTL.bit12)
#define FLAG_PROJ_REVERSE13                             (flag_PROJ_CTL.bit13)
#define FLAG_PROJ_REVERSE14                             (flag_PROJ_CTL.bit14)
#define FLAG_PROJ_REVERSE15                             (flag_PROJ_CTL.bit15)

/*_____ D E F I N I T I O N S ______________________________________________*/

volatile unsigned short counter_tick = 0U;
volatile unsigned long ostmr_tick = 0U;

#define BTN_PRESSED_LONG                                (2500U)

#pragma section privateData

const unsigned char dummy_3 = 0x5AU;

volatile unsigned char dummy_2 = 0xFFU;

volatile unsigned char dummy_1;

#pragma section default

volatile unsigned long g_u32_counter = 0U;

unsigned char g_uart0rxbuf = 0U;                                 /* UART0 receive buffer */
unsigned char g_uart0rxerr = 0U;                                 /* UART0 receive error status */

unsigned char g_adcflag = 0U;
unsigned char g_adc2flag = 0U;
unsigned short g_adcbuf[5] = {0U};

#define ADC_SG_POLL_TIMEOUT                             (0x0001FFFFUL)
#define ADC_SG1_SEF_MASK                                (1UL << 1U)
#define ADC_SG1_ACT_MASK                                (1UL << 9U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/



void ostmr_tick_counter(void)
{
	ostmr_tick++;
}

void ostmr_1ms_IRQ(void)
{
	ostmr_tick_counter();
}

void ostimer_dealyms(unsigned long ms)
{
    R_Config_OSTM0_Start();
    ostmr_tick = 0U;

    while(ostmr_tick < ms);

    R_Config_OSTM0_Stop();

}

unsigned short get_tick(void)
{
	return (counter_tick);
}

void set_tick(unsigned short t)
{
	counter_tick = t;
}

void tick_counter(void)
{
	counter_tick++;
    if (get_tick() >= 60000U)
    {
        set_tick(0U);
    }
}

void delay_ms(unsigned long ms)
{
    unsigned long tickstart = get_tick();
    unsigned long wait = ms;
	unsigned long tmp = 0U;
	
    while (1)
    {
		if (get_tick() > tickstart)	// tickstart = 59000 , tick_counter = 60000
		{
			tmp = get_tick() - tickstart;
		}
		else // tickstart = 59000 , tick_counter = 2048
		{
			tmp = 60000U -  tickstart + get_tick();
		}		
		
		if (tmp > wait)
			break;
    }
}

unsigned char R_PORT_GetGPIOLevel(unsigned short n,unsigned char Pin)
{
    uint16_t PortLevel;

    switch(n)
    {
        case 0U:
            PortLevel = PORT.PPR0;
            break;
        case 8U:
            PortLevel = PORT.PPR8;
            break;
        case 9U:
            PortLevel = PORT.PPR9;
            break;
        case 10U:
            PortLevel = PORT.PPR10;
            break;
        case 11U:
            PortLevel = PORT.PPR11;
            break;
        case 0x2C8U:
            PortLevel = PORT.APPR0;
            break;
    }
    PortLevel &= 1U<<Pin;
    
    if(PortLevel == 0U)
    {
        return 0U;
    }
    else
    {
        return 1U;
    }
}

static unsigned char adc_wait_scan_end(uint32_t sef_mask, uint32_t sgact_mask)
{
    uint32_t sgstr;
    unsigned long timeout = ADC_SG_POLL_TIMEOUT;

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

static void adc_diag_log_ad_conversion_circuit(void)
{
    const adc_diag_report_t * p_report = ADC_Diag_GetReport();

    if (p_report->ad_conversion_circuit.valid == 0U)
    {
        tiny_printf("diag A/D conversion circuit (38.5.1) read fail\r\n");
        return;
    }

    tiny_printf("diag A/D conversion circuit (38.5.1): adc=0x%04X exp=0x%04X (%s)\r\n",
                p_report->ad_conversion_circuit.measured,
                p_report->ad_conversion_circuit.expected,
                (p_report->ad_conversion_circuit.pass != 0U) ? "OK" : "NG");
}

static void adc_diag_log_channel_multiplexer(void)
{
    unsigned char i;
    const adc_diag_report_t * p_report = ADC_Diag_GetReport();

    if (p_report->channel_multiplexer.valid == 0U)
    {
        tiny_printf("diag Channel Multiplexer (38.5.2) read fail\r\n");
        return;
    }

    tiny_printf("diag Channel Multiplexer (38.5.2) (%s),", (p_report->channel_multiplexer.overall_pass != 0U) ? "OK" : "NG");
    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        uint8_t channel = ADC_Diag_GetScanChannel(i);
        tiny_printf("CH%u:0x%04X/0x%04X,", (unsigned int)channel,
                    p_report->channel_multiplexer.measured[i],
                    p_report->channel_multiplexer.expected[i]);
    }
    tiny_printf("\r\n");
}

static void adc_diag_log_open_pins(void)
{
    unsigned char i;
    const adc_diag_report_t * p_report = ADC_Diag_GetReport();

    if (p_report->open_pins.valid == 0U)
    {
        tiny_printf("diag Open Pins (38.5.3) read fail\r\n");
        return;
    }

    tiny_printf("diag Open Pins (38.5.3): open_mask=0x%02X(%s),",
                p_report->open_pins.open_mask,
                (p_report->open_pins.overall_pass != 0U) ? "PASS" : "OPEN_DETECTED");
    for (i = 0U; i < ADC_DIAG_MUX_CHANNEL_COUNT; i++)
    {
        uint8_t channel = ADC_Diag_GetScanChannel(i);
        tiny_printf("CH%u_min:0x%04X,", (unsigned int)channel, p_report->open_pins.min_value[i]);
    }
    tiny_printf("\r\n");
}

static void adc_diag_log_th_circuit(void)
{
    const adc_diag_report_t * p_report = ADC_Diag_GetReport();

    if (p_report->th_circuit.valid == 0U)
    {
        tiny_printf("diag T&H circuit (38.5.4) read fail\r\n");
        return;
    }

    tiny_printf("diag T&H circuit (38.5.4): %s, A1:0x%04X,B:0x%04X,HOLD:0x%04X,expA:0x%04X,expB:0x%04X\r\n",
                (p_report->th_circuit.pass != 0U) ? "OK" : "NG",
                p_report->th_circuit.first_normal,
                p_report->th_circuit.second_normal,
                p_report->th_circuit.hold_value,
                p_report->th_circuit.expected_a,
                p_report->th_circuit.expected_b);
}

static void adc_diag_run_all_and_log(void)
{
    ADC_Diag_RunAll();
    adc_diag_log_ad_conversion_circuit();
    adc_diag_log_channel_multiplexer();
    adc_diag_log_open_pins();
    adc_diag_log_th_circuit();
}

void adc_read(unsigned char sel)
{
    unsigned char i = 0U;
    MD_STATUS status;
    const adc_diag_report_t * p_report = ADC_Diag_GetReport();
    UNUSED(sel);

    /* SG1 (VC11~VC15) conversion end is detected by polling SGSTR, not by ADC interrupt. */
    reset_buffer(g_adcbuf,0x00U,SIZEOF(g_adcbuf));

    if (p_report->ad_conversion_circuit.valid != 0U)
    {
        tiny_printf("adc ref:0x%04X/0x%04X(%s),",
                    p_report->ad_conversion_circuit.measured,
                    p_report->ad_conversion_circuit.expected,
                    (p_report->ad_conversion_circuit.pass != 0U) ? "OK" : "NG");
    }
    else
    {
        tiny_printf("adc ref:N/A,");
    }

    ADCA0.SGSEFCR1.UINT32 = 1U;
    R_Config_ADCA0_ScanGroup1_Start();
    R_Config_ADCA0_ScanGroup1_OperationOn();

    if (adc_wait_scan_end(ADC_SG1_SEF_MASK, ADC_SG1_ACT_MASK) == 0U)
    {
        R_Config_ADCA0_ScanGroup1_OperationOff();
        tiny_printf("adc sg1 timeout\r\n");
        return;
    }

    status = R_Config_ADCA0_ScanGroup1_GetResult(g_adcbuf, SIZEOF(g_adcbuf));
    R_Config_ADCA0_ScanGroup1_OperationOff();

    if (status != MD_OK)
    {
        tiny_printf("adc sg1 result error:%d\r\n", status);
        return;
    }

    tiny_printf("adc buffer:");
    for (i = 0U; i < SIZEOF(g_adcbuf); i++)
    {
        tiny_printf("[%d]0x%04X,", i, g_adcbuf[i]);
    }
    tiny_printf("\r\n");
}

void tmr_1ms_IRQ(void)
{
    tick_counter();

    if ((get_tick() % 1000U) == 0U)
    {
        FLAG_PROJ_TIMER_PERIOD_1000MS = 1U;
    }

    if ((get_tick() % 50U) == 0U)
    {
        FLAG_PROJ_TIMER_PERIOD_SPECIFIC = 1U;
    }

    if ((get_tick() % 50U) == 0U)
    {

    }	

}

void LED_Toggle(void)
{
    static unsigned char flag_gpio = 0U;
		
    GPIO_TOGGLE(0,14);//PORT.PNOT0 |= 1u<<14;
	
	if (!flag_gpio)
	{
		flag_gpio = 1U;
        GPIO_HIGH(P8,5);//PORT.P8 |= 1u<<5;
	}
	else
	{
		flag_gpio = 0U;
		GPIO_LOW(P8,5);//PORT.P8 &= ~(1u<<5);
	}	
}

void loop(void)
{
	// static unsigned long LOG1 = 0U;

    if (FLAG_PROJ_TIMER_PERIOD_1000MS)
    {
        FLAG_PROJ_TIMER_PERIOD_1000MS = 0U;

        g_u32_counter++;
        LED_Toggle();   
        // tiny_printf("timer:%4d\r\n",LOG1++);
    }

    if (FLAG_PROJ_TIMER_PERIOD_SPECIFIC)
    {
        FLAG_PROJ_TIMER_PERIOD_SPECIFIC = 0U;

        (void)ADC_Diag_RunAdConversionCircuit();
        adc_read(0U);
    }

    if (FLAG_PROJ_TRIG_1)
    {
        FLAG_PROJ_TRIG_1 = 0U;
        (void)ADC_Diag_RunAdConversionCircuit();
        adc_diag_log_ad_conversion_circuit();
    }

    if (FLAG_PROJ_TRIG_2)
    {
        FLAG_PROJ_TRIG_2 = 0U;
        (void)ADC_Diag_RunChannelMultiplexer();
        adc_diag_log_channel_multiplexer();
    }

    if (FLAG_PROJ_TRIG_3)
    {
        FLAG_PROJ_TRIG_3 = 0U;
        (void)ADC_Diag_RunOpenPins(ADC_DIAG_OPEN_DEFAULT_REPEAT_COUNT);
        adc_diag_log_open_pins();
    }

    if (FLAG_PROJ_TRIG_4)
    {
        FLAG_PROJ_TRIG_4 = 0U;
        (void)ADC_Diag_RunTHCircuit();
        adc_diag_log_th_circuit();
    }

    if (FLAG_PROJ_TRIG_5)
    {
        FLAG_PROJ_TRIG_5 = 0U;
        adc_diag_run_all_and_log();
    }
}

void UARTx_ErrorCheckProcess(unsigned char err)
{
    if (err)          /* Check reception error */
    {   
        /* Reception error */
        switch(err)
        {
            case _UART_PARITY_ERROR_FLAG:   /* Parity error */
                tiny_printf("uart rx:Parity Error Flag\r\n");
                break;
            case _UART_FRAMING_ERROR_FLAG:  /* Framing error */
                tiny_printf("uart rx:Framing Error Flag\r\n");
                break;
            case _UART_OVERRUN_ERROR_FLAG:  /* Overrun error */
                tiny_printf("uart rx:Overrun Error Flag\r\n");
                break;
            case _UART_BIT_ERROR_FLAG:      /* Bit error */
                tiny_printf("uart rx:Bit Error Flag\r\n");
                break;
        }
        g_uart0rxerr = 0U;
    }
}

void UARTx_Process(unsigned char rxbuf)
{    
    if (rxbuf == 0x00U)
    {
        return;
    }

    if (rxbuf > 0x7FU)
    {
        tiny_printf("invalid command\r\n");
    }
    else
    {
        tiny_printf("press:%c(0x%02X)\r\n" , rxbuf,rxbuf);   // %c :  C99 libraries.
        switch(rxbuf)
        {
            case '1':
                FLAG_PROJ_TRIG_1 = 1U;
                break;
            case '2':
                FLAG_PROJ_TRIG_2 = 1U;
                break;
            case '3':
                FLAG_PROJ_TRIG_3 = 1U;
                break;
            case '4':
                FLAG_PROJ_TRIG_4 = 1U;
                break;
            case '5':
                FLAG_PROJ_TRIG_5 = 1U;
                break;

            case 'X':
            case 'x':
            case 'Z':
            case 'z':
                RH850_software_reset();
                break;

            default:       
                // exception
                break;                
        }
    }
}

void RH850_software_reset(void)
{
    uint32_t  reg32_value;

    reg32_value = 0x00000001UL;
    WPROTR.PROTCMD0 = _WRITE_PROTECT_COMMAND;
    RESCTL.SWRESA = reg32_value;
    RESCTL.SWRESA = (uint32_t) ~reg32_value;
    RESCTL.SWRESA = reg32_value;
    while (WPROTR.PROTS0 != reg32_value)
    {
        NOP();
    }
}

void RLIN3_UART_SendChar(unsigned char c)
{
    /*
        UTS : 0 - transmission is not in progress    
    */
    while (((RLN30.LST & _UART_TRANSMISSION_OPERATED) != 0U));    
    RLN30.LUTDR.UINT16 = c;
    // RLN30.LUTDR.UINT8[L] = (unsigned char) c;  
}

void SendChar(unsigned char ch)
{
    RLIN3_UART_SendChar(ch);
}

void hardware_init(void)
{
    uint32_t i;

    EI();

    /*
        LED : 
            - LED18 > P0_14
            - LED17 > P8_5 
        UART : 
            - TX > P10_10
            - RX > P10_9    
    */
    R_Config_UART0_Receive(&g_uart0rxbuf, 1U);
    R_Config_UART0_Start();

    ADC_Diag_Init();

    /*
        ADC :
            - SG1 channel set is defined in Config_ADCA0.c / adc_diag.h
            - Diagnostic channel path uses SG2 (VCR00)
    */
    R_Config_ADCA0_SelfDiagnostic_VoltageCircuitOn();
    for (i = 0U; i < 50U; i++)
    {
        NOP();
    }
    ADCA0.SGSEFCR1.UINT32 = 1U;
    ADCA0.SGSEFCR2.UINT32 = 1U;

    /*
        Power-on self-diagnostic:
        Run full ADC diagnostic once before entering application loop.
        (Equivalent to UART command '5')
    */
    tiny_printf("power-on adc diag start\r\n");
    adc_diag_run_all_and_log();
    tiny_printf("power-on adc diag end\r\n");

    R_Config_TAUJ0_0_Start();
    R_Config_OSTM0_Start();
    
    tiny_printf("\r\nhardware_init rdy\r\n");
    tiny_printf("diag cmd:1=38.5.1,2=38.5.2,3=38.5.3,4=38.5.4,5=all\r\n");

}
