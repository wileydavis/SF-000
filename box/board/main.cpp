// Mini-J's control board: the RP2350B's pins, for core.h. One loop, one timer (the encoders, 4000 times a second), one
// interrupt (the wire coming in), and a DMA that feeds the lights.
#include "core.h"
#include <initializer_list>
#include "lights.pio.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/flash.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/structs/psm.h"
#include "hardware/sync.h"
#include "hardware/uart.h"
#include "hardware/watchdog.h"
#include "pico/rand.h"
#include "pico/stdio/driver.h"
#include "pico/stdio_usb.h"
#include "pico/stdlib.h"
#include "pico/unique_id.h"

namespace
{
constexpr uint pStatus = 0, pLedFault = 1, pLedEnable = 2, pLedData = 3, pEncSw = 4, pKey = 8, pEncAB = 12, pRole = 20, pTx = 28, pRx = 29, pFader = 40;
constexpr uint32_t kSpare = 2 * 1024 * 1024;            // where a new firmware is put by: well past the longest there can be

struct Flash
{
    bool erase (uint32_t at)                       { const auto was = save_and_disable_interrupts(); flash_range_erase (kSpare + at, FLASH_SECTOR_SIZE); restore_interrupts (was); watchdog_update(); return true; }
    bool write (uint32_t at, const uint8_t* page)  { const auto was = save_and_disable_interrupts(); flash_range_program (kSpare + at, page, FLASH_PAGE_SIZE); restore_interrupts (was); return memcmp (read() + at, page, FLASH_PAGE_SIZE) == 0; }
    const uint8_t* read() const                    { return (const uint8_t*) (XIP_BASE + kSpare); }
};

// The new firmware over the old one, from memory, with nothing else running: there is no going back from the first erase.
// About two seconds. (If the power goes in the middle, the board has to be loaded over its USB-C again: BOOT and RESET.)
uint8_t page[FLASH_PAGE_SIZE];
void __attribute__ ((noreturn)) __no_inline_not_in_flash_func (replace) (uint32_t size)
{
    (void) save_and_disable_interrupts();
    watchdog_hw->ctrl = 0;
    for (uint32_t at = 0; at < size; at += FLASH_SECTOR_SIZE)
    {
        flash_range_erase (at, FLASH_SECTOR_SIZE);
        for (uint32_t k = 0; k < FLASH_SECTOR_SIZE && at + k < size; k += FLASH_PAGE_SIZE)
        {
            volatile uint8_t* to = page; const volatile uint8_t* from = (const volatile uint8_t*) (XIP_BASE + kSpare + at + k);
            for (uint32_t i = 0; i < FLASH_PAGE_SIZE; ++i) to[i] = from[i];
            flash_range_program (at + k, page, FLASH_PAGE_SIZE);
        }
    }
    watchdog_hw->scratch[4] = 0;                // (an ordinary start)
    psm_hw->wdsel = PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS);
    watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;
    for (;;) {}
}

Flash flash;
mjb::Board<Flash> board (flash);

// ---- the wire in: a ring, filled by the interrupt
uint8_t ring[4096]; volatile uint32_t ringIn = 0; uint32_t ringOut = 0;
void __not_in_flash_func (wireIn)()             { while (uart_is_readable (uart0)) { ring[ringIn & 4095] = (uint8_t) uart_get_hw (uart0)->dr; ringIn = ringIn + 1; } }
bool __not_in_flash_func (look) (repeating_timer_t*) { board.hands.encoders ((uint8_t) (gpio_get_all() >> pEncAB)); return true; }

int dma = 0; uint32_t words[mjl::kLights];
void lightsOut()
{
    if (dma_channel_is_busy ((uint) dma)) return;
    const auto* w = board.lights.wire;
    for (int i = 0; i < mjl::kLights; ++i, w += 3) words[i] = (uint32_t) w[0] << 24 | (uint32_t) w[1] << 16 | (uint32_t) w[2] << 8;
    dma_channel_transfer_from_buffer_now ((uint) dma, words, mjl::kLights);
}
void send (const uint8_t* p, int n)
{
    uart_write_blocking (uart0, p, (size_t) n);
    if (stdio_usb_connected()) stdio_usb.out_chars ((const char*) p, n);
}
}

int main()
{
    gpio_init (pStatus); gpio_set_dir (pStatus, true);
    gpio_init (pLedEnable); gpio_set_dir (pLedEnable, true); gpio_put (pLedEnable, false);
    for (uint p : { pLedFault, pRole, pRole + 1 }) { gpio_init (p); gpio_pull_up (p); }
    for (uint p = pEncSw; p < pEncAB + 8; ++p) { gpio_init (p); gpio_pull_up (p); }

    stdio_usb_init();
    stdio_set_translate_crlf (&stdio_usb, false);
    uart_init (uart0, mjl::kBaud);
    gpio_set_function (pTx, GPIO_FUNC_UART); gpio_set_function (pRx, GPIO_FUNC_UART); gpio_pull_up (pRx);
    irq_set_exclusive_handler (UART0_IRQ, wireIn); irq_set_enabled (UART0_IRQ, true); uart_set_irq_enables (uart0, true, false);

    adc_init();
    for (uint c = 0; c < 4; ++c) adc_gpio_init (pFader + c);
    adc_set_temp_sensor_enabled (true);

    const uint offset = pio_add_program (pio0, &lights_program), sm = 0;
    pio_gpio_init (pio0, pLedData);
    pio_sm_set_consecutive_pindirs (pio0, sm, pLedData, 1, true);
    auto pc = lights_program_get_default_config (offset);
    sm_config_set_sideset_pins (&pc, pLedData);
    sm_config_set_out_shift (&pc, false, true, 24);
    sm_config_set_fifo_join (&pc, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv (&pc, (float) clock_get_hz (clk_sys) / 8.0e6f);
    pio_sm_init (pio0, sm, offset, &pc); pio_sm_set_enabled (pio0, sm, true);
    dma = dma_claim_unused_channel (true);
    auto dc = dma_channel_get_default_config ((uint) dma);
    channel_config_set_dreq (&dc, pio_get_dreq (pio0, sm, true));
    dma_channel_configure ((uint) dma, &dc, &pio0->txf[sm], words, 0, false);

    // the lights get their power with the chain already told to be dark
    sleep_ms (5); gpio_put (pLedEnable, true); sleep_ms (5); lightsOut(); sleep_ms (3);

    pico_unique_board_id_t uid; pico_get_unique_board_id (&uid);
    board.id = mjl::crc32 (uid.id, sizeof (uid.id));
    board.boot = (uint8_t) (get_rand_32() | 1);
    board.role = (uint8_t) ((gpio_get (pRole) ? 0 : 1) | (gpio_get (pRole + 1) ? 0 : 2));

    repeating_timer_t timer;
    add_repeating_timer_us (-250, look, nullptr, &timer);
    watchdog_enable (2000, true);

    uint32_t sum[4] {}, n = 0, msWas = 0, tempAt = 0;
    absolute_time_t loopAt = get_absolute_time();
    for (;;)
    {
        watchdog_update();
        const uint32_t ms = to_ms_since_boot (get_absolute_time());
        while (ringOut != ringIn) { if (ringIn - ringOut > sizeof (ring)) ringOut = ringIn - (uint32_t) sizeof (ring); board.byte (0, ring[ringOut++ & 4095], ms, send); }
        for (int k = 0, b; k < 512 && (b = getchar_timeout_us (0)) >= 0; ++k) board.byte (1, (uint8_t) b, ms, send);

        for (uint c = 0; c < 4; ++c) { adc_select_input (c); (void) adc_read(); sum[c] += adc_read(); }
        if (++n == 16) { uint16_t v[4]; for (int c = 0; c < 4; ++c) { v[c] = (uint16_t) (sum[c] / 16); sum[c] = 0; } n = 0; board.hands.faders (v); }
        if (ms != msWas)
        {
            msWas = ms;
            board.hands.switches ((uint8_t) ~(gpio_get_all() >> pEncSw), ms);
            board.fault = ! gpio_get (pLedFault);
            gpio_put (pStatus, board.linked (ms) || (ms / 250 & 1));
            if (ms - tempAt >= 1000) { tempAt = ms; adc_select_input (ADC_TEMPERATURE_CHANNEL_NUM); (void) adc_read(); board.tempC10 = (int16_t) (270.0f - ((float) adc_read() * 3.3f / 4096.0f - 0.706f) / 0.001721f * 10.0f); }
        }
        board.tick (ms, send);
        if (board.lightsDue (ms)) { board.lights.work (board.fault, ms); lightsOut(); }
        if (board.update.go) { sleep_ms (20); replace (board.update.size); }

        const auto now = get_absolute_time();
        const auto took = absolute_time_diff_us (loopAt, now);
        loopAt = now;
        if (took > board.slowestUs) board.slowestUs = (uint16_t) (took > 65535 ? 65535 : took);
    }
}
