/******************************************************************************
 * USBComposite for STM32duino (HAL-based port)
 *
 * STM32F1 USB device interrupt dispatch and suspend/resume state machine.
 * Derived from libmaple's usb.c (LeafLabs, MIT license), with:
 *   - clock/NVIC setup moved to the HAL glue (usb_hal.c)
 *   - the USB low-priority interrupt handler defined directly (overriding
 *     the weak default in the CMSIS startup file)
 *   - the Maple/CAN sharing hooks removed
 *****************************************************************************/

#include "usb.h"
#include "usb_hal.h"

/* Private headers */
#include "usb_reg_map.h"
#include "usb_lib_globals.h"

/* usb_lib headers */
#include "usb_lib/usb_type.h"
#include "usb_lib/usb_core.h"

static void dispatch_ctr_lp(void);

/*
 * usb_lib/ globals
 */

uint16 SaveTState;              /* caches TX status for later use */
uint16 SaveRState;              /* caches RX status for later use */

/* In the Maple core these objects were provided (weak) by the core's CDC
 * ACM driver; this port is self-contained, so define them here.
 * usb_generic_enable() fills them in before the stack is started. */
DEVICE Device_Table;
DEVICE_PROP Device_Property;
USER_STANDARD_REQUESTS User_Standard_Requests;

/*
 * Other state
 */

typedef enum {
    RESUME_EXTERNAL,
    RESUME_INTERNAL,
    RESUME_LATER,
    RESUME_WAIT,
    RESUME_START,
    RESUME_ON,
    RESUME_OFF,
    RESUME_ESOF
} RESUME_STATE;

struct {
    volatile RESUME_STATE eState;
    volatile uint8 bESOFcnt;
} ResumeS;

static usblib_dev usblib = {
    .irq_mask = USB_ISR_MSK,
    .state = USB_UNCONNECTED,
    .prevState = USB_UNCONNECTED,
};
usblib_dev *USBLIB = &usblib;

/*
 * Routines
 */

bool usb_init_usblib(usblib_dev *dev,
                     void (**ep_int_in)(void),
                     void (**ep_int_out)(void)) {
    if (!usb_hal_init())
        return false;

    dev->ep_int_in = ep_int_in;
    dev->ep_int_out = ep_int_out;

    /* usb_lib/ declares both and then assumes that pFoo points to Foo. */
    pInformation = &Device_Info;
    pProperty = &Device_Property;
    pUser_Standard_Requests = &User_Standard_Requests;

    pInformation->ControlState = 2; /* FIXME [0.0.12] use
                                       CONTROL_STATE enumerator */
    pProperty->Init();
    return true;
}

static void usb_suspend(void) {
    uint16 cntr;

    cntr = USB_BASE->CNTR;
    cntr |= USB_CNTR_FSUSP;
    USB_BASE->CNTR = cntr;
    cntr |= USB_CNTR_LP_MODE;
    USB_BASE->CNTR = cntr;

    USBLIB->prevState = USBLIB->state;
    USBLIB->state = USB_SUSPENDED;
}

void usb_power_off(void) {
    USB_BASE->CNTR = USB_CNTR_FRES;
    USB_BASE->ISTR = 0;
    USB_BASE->CNTR = USB_CNTR_FRES + USB_CNTR_PDWN;
}

static void usb_resume_init(void) {
    uint16 cntr;

    cntr = USB_BASE->CNTR;
    cntr &= ~USB_CNTR_LP_MODE;
    USB_BASE->CNTR = cntr;

    /* Enable interrupt lines */
    USB_BASE->CNTR = USB_ISR_MSK;
}

static void usb_resume(RESUME_STATE eResumeSetVal) {
    uint16 cntr;

    if (eResumeSetVal != RESUME_ESOF) {
        ResumeS.eState = eResumeSetVal;
    }

    switch (ResumeS.eState) {
    case RESUME_EXTERNAL:
        usb_resume_init();
        ResumeS.eState = RESUME_OFF;
        USBLIB->state = USBLIB->prevState;
        break;
    case RESUME_INTERNAL:
        usb_resume_init();
        ResumeS.eState = RESUME_START;
        break;
    case RESUME_LATER:
        ResumeS.bESOFcnt = 2;
        ResumeS.eState = RESUME_WAIT;
        break;
    case RESUME_WAIT:
        ResumeS.bESOFcnt--;
        if (ResumeS.bESOFcnt == 0) {
            ResumeS.eState = RESUME_START;
        }
        break;
    case RESUME_START:
        cntr = USB_BASE->CNTR;
        cntr |= USB_CNTR_RESUME;
        USB_BASE->CNTR = cntr;
        ResumeS.eState = RESUME_ON;
        ResumeS.bESOFcnt = 10;
        break;
    case RESUME_ON:
        ResumeS.bESOFcnt--;
        if (ResumeS.bESOFcnt == 0) {
            cntr = USB_BASE->CNTR;
            cntr &= ~USB_CNTR_RESUME;
            USB_BASE->CNTR = cntr;
            USBLIB->state = USBLIB->prevState;
            ResumeS.eState = RESUME_OFF;
        }
        break;
    case RESUME_OFF:
    case RESUME_ESOF:
    default:
        ResumeS.eState = RESUME_OFF;
        break;
    }
}

/* USB low-priority interrupt (shared with CAN1 RX0 on STM32F1).
 * Overrides the weak default handler from the CMSIS startup file.
 * NOTE: do not enable the core's own USB stack (USBDevice / "USB: CDC/HID"
 * board menu) at the same time as this library: both would claim this IRQ. */
void USB_LP_CAN1_RX0_IRQHandler(void) {
    uint16 istr = USB_BASE->ISTR;

    /* Use USB_ISR_MSK to only include code for bits we care about. */

#if (USB_ISR_MSK & USB_ISTR_RESET)
    if (istr & USB_ISTR_RESET & USBLIB->irq_mask) {
        USB_BASE->ISTR = ~USB_ISTR_RESET;
        pProperty->Reset();
    }
#endif

#if (USB_ISR_MSK & USB_ISTR_PMAOVR)
    if (istr & USB_ISTR_PMAOVR & USBLIB->irq_mask) {
        USB_BASE->ISTR = ~USB_ISTR_PMAOVR;
    }
#endif

#if (USB_ISR_MSK & USB_ISTR_ERR)
    if (istr & USB_ISTR_ERR & USBLIB->irq_mask) {
        USB_BASE->ISTR = ~USB_ISTR_ERR;
    }
#endif

#if (USB_ISR_MSK & USB_ISTR_WKUP)
    if (istr & USB_ISTR_WKUP & USBLIB->irq_mask) {
        USB_BASE->ISTR = ~(USB_ISTR_WKUP | USB_ISTR_SUSP);
        usb_resume(RESUME_EXTERNAL);
    }
#endif

#if (USB_ISR_MSK & USB_ISTR_SUSP)
    if (istr & USB_ISTR_SUSP & USBLIB->irq_mask) {
        usb_suspend();
        /* clear of the ISTR bit must be done after setting of CNTR_FSUSP */
        USB_BASE->ISTR = ~(USB_ISTR_WKUP | USB_ISTR_SUSP);
    }
#endif

#if (USB_ISR_MSK & USB_ISTR_SOF)
    if (istr & USB_ISTR_SOF & USBLIB->irq_mask) {
        USB_BASE->ISTR = ~USB_ISTR_SOF;
    }
#endif

#if (USB_ISR_MSK & USB_ISTR_ESOF)
    if (istr & USB_ISTR_ESOF & USBLIB->irq_mask) {
        USB_BASE->ISTR = ~USB_ISTR_ESOF;
        /* resume handling timing is made with ESOFs */
        usb_resume(RESUME_ESOF); /* request without change of the machine state */
    }
#endif

    /*
     * Service the correct transfer interrupt.
     */

#if (USB_ISR_MSK & USB_ISTR_CTR)
    if (istr & USB_ISTR_CTR & USBLIB->irq_mask) {
        dispatch_ctr_lp();
    }
#endif
}

/*
 * Auxiliary routines
 */

static inline uint8 dispatch_endpt_zero(uint16 istr_dir);
static inline void dispatch_endpt(uint8 ep);
static inline void set_rx_tx_status0(uint16 rx, uint16 tx);

static void handle_setup0(void);
static void handle_in0(void);
static void handle_out0(void);

static void dispatch_ctr_lp() {
    uint16 istr;

    while (((istr = USB_BASE->ISTR) & USB_ISTR_CTR) != 0) {
        /* RM0008 says CTR is read-only, but ST's firmware claims it's
         * clear-only; clear it here as ST's code does. */
        USB_BASE->ISTR = ~USB_ISTR_CTR;
        uint8 ep_id = istr & USB_ISTR_EP_ID;
        if (ep_id == 0) {
            if (dispatch_endpt_zero(istr & USB_ISTR_DIR)) {
                return;
            }
        } else {
            dispatch_endpt(ep_id);
        }
    }
}

/* Dataflow on endpoint 0 RX/TX status is based off of ST's code, and is
 * ugly/confusing in its use of SaveRState/SaveTState. */
static inline uint8 dispatch_endpt_zero(uint16 istr_dir) {
    uint32 epr = (uint16)USB_BASE->EP[0];

    if (!(epr & (USB_EP_CTR_TX | USB_EP_SETUP | USB_EP_CTR_RX))) {
        return 0;
    }

    /* Cache RX/TX statuses in SaveRState/SaveTState, respectively. */
    SaveRState = epr & USB_EP_STAT_RX;
    SaveTState = epr & USB_EP_STAT_TX;

    /* Set actual RX/TX statuses to NAK while we're thinking */
    set_rx_tx_status0(USB_EP_STAT_RX_NAK, USB_EP_STAT_TX_NAK);

    if (istr_dir == 0) {
        /* DIR=0: IN transaction (data transmitted to the host). */
        ASSERT_FAULT(epr & USB_EP_CTR_TX);
        usb_clear_ctr_tx(USB_EP0);
        handle_in0();
    } else {
        /* DIR=1: OUT transaction or SETUP. */
        if (epr & USB_EP_CTR_TX) {
            usb_clear_ctr_tx(USB_EP0);
            handle_in0();
        } else {                /* SETUP or CTR_RX */
            /* SETUP is held constant while CTR_RX is set, so clear it
             * either way */
            usb_clear_ctr_rx(USB_EP0);
            if (epr & USB_EP_SETUP) {
                handle_setup0();
            } else {            /* CTR_RX */
                handle_out0();
            }
        }
    }

    set_rx_tx_status0(SaveRState, SaveTState);
    return 1;
}

static inline void dispatch_endpt(uint8 ep) {
    uint32 epr = USB_BASE->EP[ep];
    if (epr & USB_EP_CTR_RX) {
        usb_clear_ctr_rx(ep);
        (USBLIB->ep_int_out[ep - 1])();
    }
    if (epr & USB_EP_CTR_TX) {
        usb_clear_ctr_tx(ep);
        (USBLIB->ep_int_in[ep - 1])();
    }
}

static inline void set_rx_tx_status0(uint16 rx, uint16 tx) {
    usb_set_ep_rx_stat(USB_EP0, rx);
    usb_set_ep_tx_stat(USB_EP0, tx);
}

static void handle_setup0(void) {
    Setup0_Process();
}

static void handle_in0(void) {
    In0_Process();
}

static void handle_out0(void) {
    Out0_Process();
}