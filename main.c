/*******************************************************************************
* File Name:   main.c
*
* Description: This is the source code for the flash ECC fault example for
*              ModusToolbox.
*
* Related Document: See README.md
*
*
*******************************************************************************
 * (c) 2025, Infineon Technologies AG, or an affiliate of Infineon
 * Technologies AG. All rights reserved.
 * This software, associated documentation and materials ("Software") is
 * owned by Infineon Technologies AG or one of its affiliates ("Infineon")
 * and is protected by and subject to worldwide patent protection, worldwide
 * copyright laws, and international treaty provisions. Therefore, you may use
 * this Software only as provided in the license agreement accompanying the
 * software package from which you obtained this Software. If no license
 * agreement applies, then any use, reproduction, modification, translation, or
 * compilation of this Software is prohibited without the express written
 * permission of Infineon.
 *
 * Disclaimer: UNLESS OTHERWISE EXPRESSLY AGREED WITH INFINEON, THIS SOFTWARE
 * IS PROVIDED AS-IS, WITH NO WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING, BUT NOT LIMITED TO, ALL WARRANTIES OF NON-INFRINGEMENT OF
 * THIRD-PARTY RIGHTS AND IMPLIED WARRANTIES SUCH AS WARRANTIES OF FITNESS FOR A
 * SPECIFIC USE/PURPOSE OR MERCHANTABILITY.
 * Infineon reserves the right to make changes to the Software without notice.
 * You are responsible for properly designing, programming, and testing the
 * functionality and safety of your intended application of the Software, as
 * well as complying with any legal requirements related to its use. Infineon
 * does not guarantee that the Software will be free from intrusion, data theft
 * or loss, or other breaches ("Security Breaches"), and Infineon shall have
 * no liability arising out of any Security Breaches. Unless otherwise
 * explicitly approved by Infineon, the Software may not be used in any
 * application where a failure of the Product or any consequences of the use
 * thereof can reasonably be expected to result in personal injury.
*******************************************************************************/

/*******************************************************************************
* Header Files
*******************************************************************************/
#include "cybsp.h"
#include "cy_pdl.h"
#include "mtb_hal.h"
#include "cy_retarget_io.h"
#include <inttypes.h>

/*******************************************************************************
* Macros
***********************************************************************a********/
/* Assign the user fault GPIO interrupt number and priority */
#define FAULT_IRQ_NUM           (NvicMux3_IRQn)
#define FAULT_INTR_NUM          ((FAULT_IRQ_NUM << CY_SYSINT_INTRSRC_MUXIRQ_SHIFT) | cpuss_interrupts_fault_0_IRQn)
#define FAULT_INTR_PRIORITY     (3u)

/* The address of code flash fault testing */
#define FLASH_FAULT_TEST_ADDR   CY_FLASH_SM_SBM_BASE

/* Get 64 bits flash data */
#define GET_FLASH_DATA_64BIT(addr)  (*(volatile uint64_t *)(addr))

/* Flash test data */
#define FLASH_TEST_DATA0        (0x020142672400FF00ULL)
#define FLASH_TEST_DATA1        (0x0201424902014240ULL)

/* Error injection types */
#define INJECT_ERROR_1BIT       (1u)
#define INJECT_ERROR_2BIT       (2u)

/*******************************************************************************
* Data Structures
*******************************************************************************/
/* Data type for 128bit variable */
typedef struct
{
    uint64_t uint64_lo;
    uint64_t uint64_hi;
} stc_uint128_t;

/*******************************************************************************
* Global Variables
*******************************************************************************/
/* For the Retarget-IO (Debug UART) usage */
static cy_stc_scb_uart_context_t  DEBUG_UART_context;   /* Debug UART context */
static mtb_hal_uart_t DEBUG_UART_hal_obj;               /* Debug UART HAL object */

/* Flash testing data */
uint64_t pattern[(CY_FLASH_SIZEOF_ROW/8)] = {FLASH_TEST_DATA0, FLASH_TEST_DATA1};

/*******************************************************************************
* Function Prototypes
*******************************************************************************/
/* Initialize fault structure */
void init_fault_structure(void);

/* Calculate code flash ECC parity for specified 64bit value */
uint8_t generate_code_flash_ecc_parity(uint64_t word);

/* Inject Flash ECC errors */
void inject_flash_ecc_error(uint32_t flash_address, uint64_t flash_data, uint8_t error_type);


/*******************************************************************************
* Function Definitions
*******************************************************************************/


/*******************************************************************************
* Function Name: main
********************************************************************************
* Summary:
* This is the main function.
*
* Parameters:
*  void
*
* Return:
*  int
*
*******************************************************************************/
int main(void)
{
    cy_rslt_t result;
    uint32_t read_value;

    /* Initialize the device and board peripherals */
    result = cybsp_init();
    /* Board init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }

    /* Initialize the debug UART */
    result = Cy_SCB_UART_Init(CYBSP_DEBUG_UART_HW, &CYBSP_DEBUG_UART_config, &DEBUG_UART_context);
    /* UART init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }
    Cy_SCB_UART_Enable(CYBSP_DEBUG_UART_HW);

    /* Setup the HAL UART */
    result = mtb_hal_uart_setup(&DEBUG_UART_hal_obj, &CYBSP_DEBUG_UART_hal_config, &DEBUG_UART_context, NULL);
    /* HAL UART init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }

    /* Initialize retarget-io to use the debug UART port */
    result = cy_retarget_io_init(&DEBUG_UART_hal_obj);
    /* retarget-io init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }
    
    /* \x1b[2J\x1b[;H - ANSI ESC sequence for clear screen */
    printf("\x1b[2J\x1b[;H");
    printf("********************************************************************************\r\n");
    printf("PDL: Fault handling example\r\n");
    printf("********************************************************************************\r\n");
    printf("Press 'c' to generate Flash correctable ECC error\r\n");
    printf("Press 'n' to generate Flash non-correctable ECC error\r\n\n");

    /* Initialize fault structure */
    init_fault_structure();

    /* Enable global interrupts */
    __enable_irq();

    /* Initialize Flash */
    Cy_Flash_Init();

    /* Enable code flash ECC */
    Cy_Flashc_MainECCEnable();

    /* Set FLASHC to silent mode to avoid system halt on ECC error */
    FLASHC_FLASH_CTL |= FLASHC_V2_FLASH_CTL_MAIN_ERR_SILENT_Msk;

    /* If test data is not correct, write test pattern */
    if((GET_FLASH_DATA_64BIT(FLASH_FAULT_TEST_ADDR) != FLASH_TEST_DATA0) 
        || (GET_FLASH_DATA_64BIT(FLASH_FAULT_TEST_ADDR + 8) != FLASH_TEST_DATA1))
    {
        /* Enable code flash write function */
        Cy_Flashc_MainWriteEnable();

        /* Erase sector */
        if(CY_FLASH_DRV_SUCCESS != Cy_Flash_EraseSector((uint32_t)FLASH_FAULT_TEST_ADDR))
        {
            printf("Flash erase sector failed!!!\r\n\n");
            CY_ASSERT(0);
        }
        
        /* Write test pattern */
        if(CY_FLASH_DRV_SUCCESS != Cy_Flash_ProgramRow((uint32_t)FLASH_FAULT_TEST_ADDR, (uint32_t *)&pattern))
        {
            printf("Flash write pattern_a failed!!!\r\n\n");
            CY_ASSERT(0);
        }

        printf("Erase flash sector and write pattern success!\r\n\r\n");

        /* Disable code flash write function */
        Cy_Flashc_MainWriteDisable();
    }

    for (;;)
    {
        /* Read UART input */
        read_value = Cy_SCB_UART_Get(CYBSP_DEBUG_UART_HW);
        if(read_value != CY_SCB_UART_RX_NO_DATA)
        {
            if ((uint8_t)read_value == 'c')
            {
                printf("Generating Flash correctable ECC error...\r\n");
                /* Inject 1-bit ECC error */
                inject_flash_ecc_error(FLASH_FAULT_TEST_ADDR, FLASH_TEST_DATA0, INJECT_ERROR_1BIT);
            }
            else if((uint8_t)read_value == 'n')
            {
                printf("Generating Flash non-correctable ECC error...\r\n");
                /* Inject 2-bit ECC error */
                inject_flash_ecc_error(FLASH_FAULT_TEST_ADDR+8, FLASH_TEST_DATA1, INJECT_ERROR_2BIT);
            }
        }
    }
}

/*******************************************************************************
* Function Name: inject_flash_ecc_error
********************************************************************************
* Summary:
* This function injects Flash ECC errors.
*
* Parameters:
*  flash_address: flash address for error injection
*  flash_data:    flash data
*  error_type:    type of error to inject (1-bit or 2-bit)
*
* Return:
*  void
*
*******************************************************************************/
void inject_flash_ecc_error(uint32_t flash_address, uint64_t flash_data, uint8_t error_type)
{
    uint8_t parity = 0;
    volatile uint64_t read_data = 0;

     /* Generate code flash ECC parity */
    parity = generate_code_flash_ecc_parity(flash_data);

    /* Change one bit for error injection */
    if(error_type == INJECT_ERROR_1BIT)
    {
        parity ^= 1;
    }
    /* Change two bit for error injection */
    else if(error_type == INJECT_ERROR_2BIT)
    {
        parity ^= 3;
    }

    /* Flash ECC error injection */
    if(CY_FLASH_DRV_SUCCESS != Cy_Flashc_InjectECC(CY_FLASH_MAIN_REGION, flash_address, parity))
    {
        printf("Flash inject ecc failed!!!\r\n\n");
        CY_ASSERT(0);
    }

    Cy_SysLib_Delay(10);

    /* Read flash data it will trigger ECC fault */
    read_data = GET_FLASH_DATA_64BIT(flash_address);

    /* Disables ECC injection */
    Cy_Flashc_InjectECC_Disable(CY_FLASH_MAIN_REGION);

    printf("Read flash data: 0x%08" PRIx32 " 0x%08" PRIx32 "\r\n\n", (uint32_t)read_data, (uint32_t)(read_data >> 32));
}

/*******************************************************************************
* Function Name: fault_interrupt_handler
********************************************************************************
* Summary:
* This is the interrupt handler function for fault.
*
* Parameters:
*  none
*
*******************************************************************************/
static void fault_interrupt_handler(void)
{
    /* Get the fault source */
    cy_en_SysFault_source_t fault_source = Cy_SysFault_GetErrorSource(FAULT_STRUCT0);
    /* Get fault data 0 and data 1 */
    uint32_t fault_data0 = Cy_SysFault_GetFaultData(FAULT_STRUCT0, CY_SYSFAULT_DATA0);
    uint32_t fault_data1 = Cy_SysFault_GetFaultData(FAULT_STRUCT0, CY_SYSFAULT_DATA1);

    /* Main flash correctable ECC error */
    if(CY_SYSFAULT_FLASHC_MAIN_C_ECC == fault_source)
    {
        printf("Fault detected: Flash correctable ECC error\r\n");
        printf("Violating address:  0x%08" PRIx32 "\r\n", (fault_data0 | 0x10000000));
        printf("Information:        0x%08" PRIx32 "\r\n", fault_data1);
    }
    /* Main flash non-correctable ECC error */
    else if(CY_SYSFAULT_FLASHC_MAIN_NC_ECC == fault_source)
    {
        printf("Fault detected: Flash non-correctable ECC error\r\n");
        printf("Violating address:  0x%08" PRIx32 "\r\n", (fault_data0 | 0x10000000));
        printf("Information:        0x%08" PRIx32 "\r\n", fault_data1);
    }
    else
    {
        printf("Fault detected: fault source ID = %" PRIu32 "\r\n", (uint32_t)fault_source);
        printf("Fault data 0:       0x%08" PRIx32 "\r\n", fault_data0);
        printf("Fault data 1:       0x%08" PRIx32 "\r\n", fault_data1);
    }

    /* Clear fault interrupt flag */
    Cy_SysFault_ClearInterrupt(FAULT_STRUCT0);

    /* Clear fault status */
    Cy_SysFault_ClearStatus(FAULT_STRUCT0);
}

/*******************************************************************************
* Function Name: init_fault_structure
********************************************************************************
* Summary:
* This function configures fault report settings and register fault in Fault0.
*
* Parameters:
*  void
*
* Return:
*  void
*
*******************************************************************************/
void init_fault_structure(void)
{
    /* clear status */
    Cy_SysFault_ClearStatus(FAULT_STRUCT0);

    /* Enable main flash correctable and non-correctable ECC error */
    Cy_SysFault_SetMaskByIdx(FAULT_STRUCT0, (cy_en_SysFault_source_t)CPUSS_FLASHC_MAIN_C_ECC);
    Cy_SysFault_SetMaskByIdx(FAULT_STRUCT0, (cy_en_SysFault_source_t)CPUSS_FLASHC_MAIN_NC_ECC);
    
    /* Enable fault interrupt */
    Cy_SysFault_SetInterruptMask(FAULT_STRUCT0);

    cy_stc_SysFault_t sysFault_cfg_hole =
    {
        .ResetEnable   = false,
        .OutputEnable  = true,
        .TriggerEnable = false,
    };
    /* Initializes the SysFault for recording faults */
    if(CY_SYSFAULT_SUCCESS != Cy_SysFault_Init(FAULT_STRUCT0, &sysFault_cfg_hole))
    {
        CY_ASSERT(0);
    }

    /* Configure fault interrupt */
    cy_stc_sysint_t fault_int_cfg =
    {
        .intrSrc = FAULT_INTR_NUM,
        .intrPriority = FAULT_INTR_PRIORITY
    };
    Cy_SysInt_Init(&fault_int_cfg, fault_interrupt_handler);
    NVIC_ClearPendingIRQ(FAULT_IRQ_NUM);
    NVIC_EnableIRQ(FAULT_IRQ_NUM);
}

/*******************************************************************************
* Function Name: do_AND_128bit
********************************************************************************
* Summary: Do logical AND operation on two 128bit values
*
* Parameters:
 *  a - 1st value
 *  b - 2nd value
*
* Return:
*  stc_uint128_t - code word
*
*******************************************************************************/
static stc_uint128_t do_AND_128bit(stc_uint128_t a, stc_uint128_t b)
{
    stc_uint128_t result;
    result.uint64_lo = a.uint64_lo & b.uint64_lo;
    result.uint64_hi = a.uint64_hi & b.uint64_hi;
    return result;
}

/*******************************************************************************
* Function Name: do_AND_128bit
********************************************************************************
* Summary:
*   Do reduction XOR operation on specified 128bit value and get the parity
*
* Parameters:
*   data - target value
*
* Return:
*  uint8_t - parity
*
*******************************************************************************/
static uint8_t do_Reduction_XOR_128bit(stc_uint128_t data)
{
    uint64_t parity = 0;
    uint64_t bit = 0;

    for(uint64_t iPos = 0; iPos < 64; iPos++)
    {
        bit = (data.uint64_lo & (1ull << iPos)) >> iPos;
        parity ^= bit;
        bit = (data.uint64_hi & (1ull << iPos)) >> iPos;
        parity ^= bit;
    }

    return (uint8_t)parity;
}

/*******************************************************************************
* Function Name: generate_code_flash_ecc_parity
********************************************************************************
* Summary: Calculate code flash ECC parity for specified 64bit value.
*
* Parameters:
*  word - target value
*
* Return:
*  uint8_t - parity
*
*******************************************************************************/
uint8_t generate_code_flash_ecc_parity(uint64_t word)
{
    static const stc_uint128_t Code_Flash_ECC_P[8] =
    {
        {0x44844a88952aad5bULL, 0x01bfbb75be3a72dcULL},
        {0x1108931126b3366dULL, 0x02df76f9dd99b971ULL},
        {0x06111c2238c3c78eULL, 0x04efcf9f9ad5ce97ULL},
        {0x9821e043c0fc07f0ULL, 0x08f7ecf6ed674e6cULL},
        {0xe03e007c00fff800ULL, 0x10fb7baf6ba6b5a6ULL},
        {0xffc0007fff000000ULL, 0x20fdb7cef36cab5bULL},
        {0xffffff8000000000ULL, 0x40fedd7b74db55abULL},
        {0xd44225844ba65cb7ULL, 0x807f000007ffffffULL}
    };

    stc_uint128_t cw;
    cw.uint64_lo = word;
    cw.uint64_hi = 0x0000000000000108ULL;

    uint8_t ecc = 0;
    for (uint32_t i = 0; i < (sizeof(Code_Flash_ECC_P) / sizeof(Code_Flash_ECC_P[0])); i++)
    {
        ecc |= (do_Reduction_XOR_128bit(do_AND_128bit(cw, Code_Flash_ECC_P[i])) << i);
    }

    return ecc;
}

/* [] END OF FILE */
