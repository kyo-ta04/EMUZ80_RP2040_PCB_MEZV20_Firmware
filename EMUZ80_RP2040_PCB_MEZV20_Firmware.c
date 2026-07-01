/*
 * EMUZ80_RP2040_PCB_MEZV20_Firmware
 *
 * @tendai22plus さんの EMUZ80_RP2040_PCB と
 * @S_Okue さんの MEZV20 を使って、
 * Z80 DIP40 フットプリントに NEC uPD70116 V30の信号を組み替えて動作させるための
 * RP2040 ファームウェアです。
 *
 * 秋月電子通商 AE-RP2040 ボード上で動作。
 * RP2040 が 64KB RAM + i8251 互換 USART をエミュレート。
 *
 * Author:  DragonBallEZ
 * License: MIT
 */

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/time.h" // アラーム機能に必要
#include "pico/multicore.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/structs/sio.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "tusb.h" // TinyUSB

#define MEMORY_SIZE 65536

// === Easy Overclock Configuration ===
// Change this one value to switch clock speed (under 300MHz recommended)
// Common good values: 200000, 250000, 266667, 280000
#define TARGET_SYS_CLK_KHZ 288000
// #define TARGET_SYS_CLK_KHZ 125000

// V30に供給するクロック周波数（Hz）
//   - システムクロック125MHzデフォルト時: 約 8Hz 〜 62.5MHz 程度

// #define V30_CLK_HZ 12000000     // 12MHz OK
// #define V30_CLK_HZ 10000000     / 10MHz OK
#define V30_CLK_HZ 8000000      // 8MHz OK
// #define V30_CLK_HZ 5000000      // 5MHz OK
// #define V30_CLK_HZ 4000000      // 4MHz OK
// #define V30_CLK_HZ 2000000      // 2MHz
// #define V30_CLK_HZ 1000000      // 1MHz
// #define V30_CLK_HZ 100000     // 100kHz
// #define V30_CLK_HZ 1000     // 1000Hz
// #define V30_CLK_HZ 400     // 400Hz
// #define V30_CLK_HZ 100     // 100Hz
// #define V30_CLK_HZ 40     // 40Hz

#include "rom.h"

#define USARTD 0x0000
#define USARTC 0x0001

static uint8_t __attribute__((aligned(65536))) __not_in_flash("bus_memory") memory[MEMORY_SIZE];

static uint8_t bin_fff0[] = {
    0xFA,                  // FFF0 cli
    0xEA, 0x00, 0x05, 0x00, 0x00  // FFF1 jmp far 0500h
};

// テスト用プログラム（元の Python からすべて移植）
static uint8_t bin_0500[] = {
    0xFA,                   // 0500: cli 割込み禁止
    0x33, 0xC0,             // 0501: xor ax,ax
    0x8E, 0xD8,             // 0503: mov ds, ax     ; DS = 0000h
    0x8E, 0xC0,             // 0505: mov es, ax     ; ES = 0000h
    0x8E, 0xD0,             // 0507: mov ss, ax     ; SS = 0000h
    0x8B, 0x26, 0xF0, 0xFF, // 0509: mov sp, 0FFF0h ; SP = FFF0h (Top of 64KB RAM)
    0xEB, 0xFE              // 050D: jmp loop       ; Loop forever
};

static uint8_t bin2_0500[] = {
    0x33, 0xC0,       // 0500: xor ax,ax
    0x8E, 0xD8,       // 0502: mov ds, ax     ; DS = 0000h
    0x8E, 0xC0,       // 0504: mov es, ax     ; ES = 0000h
    0x8E, 0xD0,       // 0506: mov ss, ax     ; SS = 0000h
    0xBC, 0xF0, 0xFF, // 0508: mov sp, 0FFF0h ; SP = FFF0h (Top of 64KB RAM)
                      // _main_loop:
    0xA0, 0x00,0x10,  // 050B:  mov al, [01000h]  ; 1000h からALにロード
    0xFE, 0xC0,       // 050E: inc al ; AL = AL + 1
    0xA2, 0x00,0x10,  // 0510: mov [01000h], al    ; 1000hに書き戻し
    0xEB, 0xF6        // 0513: jmp _main_loop 
};

static uint8_t bin3_0500[] = {
    0x33, 0xC0,       // 0500: xor ax,ax
    0x8E, 0xD8,       // 0502: mov ds, ax     ; DS = 0000h
    0x8E, 0xC0,       // 0504: mov es, ax     ; ES = 0000h
    0x8E, 0xD0,       // 0506: mov ss, ax     ; SS = 0000h
    0xBC, 0x00, 0x20, // 0508: mov sp, 02000h ; SP = 2000h (Top of 8KB RAM)
    0xBE, 0x2D, 0x05, // 050B: mov si, #LAB_SMSG
    0xE8, 0x0D, 0x00, // 050E: call PRINT_STRING
    0xEB, 0xF8,       // 0511: jmp _main_loop
    0x50,             // 0513: push ax
    0xE4, 0x01,       // 0514: in al, 01h
    0xA8, 0x01,       // 0516: test al, 01h
    0x74, 0xFA,       // 0518: jz CO0
    0x58,             // 051A: pop ax
    0xE6, 0x00,       // 051B: out 00h, al
    0xC3,             // 051D: ret
    0x8A, 0x04,       // 051E: mov al, [si]
    0x46,             // 0520: inc si
    0x0A, 0xC0,       // 0521: or al, al
    0x74, 0x05,       // 0523: jz PRINT_DONE
    0xE8, 0xEB, 0xFF, // 0525: call VEC_OUT
    0xEB, 0xF4,       // 0528: jmp PRINT_STRING
    0xC3,             // 052A: ret
    0x0D, 0x0A,       // 052B: db 0Dh,0Ah
    0x20, 0x48, 0x65, 0x6C, 0x6C, // 052D: " Hello V20 World!"
    0x6F, 0x20, 0x56, 0x32, 0x30,
    0x20, 0x57, 0x6F, 0x72, 0x6C,
    0x64, 0x21,
    0x0D, 0x0A, 0x00  // 053E
};


#define PIN_IO_M   0
#define PIN_WR     1
#define PIN_RD     2
#define PIN_S_LG   3
#define PIN_UBE    4 // V30
#define PIN_NMI   24
#define PIN_RESET 25
#define PIN_READY 26
#define PIN_INT   27
#define PIN_CLK   28
#define PIN_ASTB  29

static void init_pins(void) {
    // Control inputs (no pulls)
    gpio_init(PIN_IO_M);   gpio_set_dir(PIN_IO_M, GPIO_IN);
    gpio_init(PIN_WR);     gpio_set_dir(PIN_WR, GPIO_IN);
    gpio_init(PIN_RD);     gpio_set_dir(PIN_RD, GPIO_IN);
    gpio_init(PIN_UBE);    gpio_set_dir(PIN_UBE, GPIO_IN);
    gpio_init(PIN_ASTB);   gpio_set_dir(PIN_ASTB, GPIO_IN);

    // Address high A8-15 inputs with pulldown
    for (int i = 0; i < 8; i++) {
        gpio_init(8 + i);
        gpio_set_dir(8 + i, GPIO_IN);
        gpio_pull_down(8 + i);
    }

    // AD0-7 bidirectional, start as inputs with pulldown
    for (int i = 0; i < 8; i++) {
        gpio_init(16 + i);
        gpio_set_dir(16 + i, GPIO_IN);
        gpio_pull_down(16 + i);
    }

    // Outputs initial values
    gpio_init(PIN_S_LG);   gpio_set_dir(PIN_S_LG, GPIO_OUT);  gpio_put(PIN_S_LG, 1);
    gpio_init(PIN_NMI);    gpio_set_dir(PIN_NMI, GPIO_OUT);   gpio_put(PIN_NMI, 0);
    gpio_init(PIN_RESET);  gpio_set_dir(PIN_RESET, GPIO_OUT); gpio_put(PIN_RESET, 1);
    gpio_init(PIN_READY);  gpio_set_dir(PIN_READY, GPIO_OUT); gpio_put(PIN_READY, 1);
    gpio_init(PIN_INT);    gpio_set_dir(PIN_INT, GPIO_OUT);   gpio_put(PIN_INT, 0);
}

static void init_clk(void) {
    gpio_set_function(PIN_CLK, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(PIN_CLK);

    uint32_t sys_clk = clock_get_hz(clk_sys);
    uint32_t target_freq = V30_CLK_HZ;

    if (target_freq == 0) target_freq = 1;

    // システムクロック125MHzデフォルトで 8Hz〜20MHz以上（最大62.5MHz程度）を出せるよう計算
    // 実際の周波数 = sys_clk / ((wrap + 1) * divider)
    uint32_t period = (sys_clk + (target_freq / 2)) / target_freq;

    uint16_t wrap;
    float divider;

    if (period > 65536) {
        // 低周波数側：wrap最大 + dividerで調整（最低約7.5Hz程度まで）
        divider = (float)period / 65536.0f;
        wrap = 65535;
    } else {
        // 高周波数側：divider=1.0 + wrapを小さくして高周波数対応
        divider = 1.0f;
        wrap = (uint16_t)(period - 1);
    }

    // divider範囲: 1.0 ～ 255.9375 (RP2040 PWMの最大)
    if (divider < 1.0f) divider = 1.0f;
    if (divider > 255.9375f) divider = 255.9375f;

    // 50% dutyを維持するため、最小period=2 (wrap=1) に制限（最大約62.5MHz）
    if (wrap < 1) {
        wrap = 1;
    }

    pwm_set_clkdiv(slice, divider);
    pwm_set_wrap(slice, wrap);
    pwm_set_chan_level(slice, PWM_CHAN_A, (wrap + 1) / 2);  // 50% duty
    pwm_set_enabled(slice, true);
}

// 1. 割り込み時に呼び出されるコールバック関数
int64_t my_alarm_callback(alarm_id_t id, void *user_data) {
    printf("RESET-OFF\n");
    gpio_put(PIN_RESET, 0); // RESET-OFF
    return 0; 
}


// 通信専用のコア0,1で共有するUART通信のためのグローバル変数
static volatile uint8_t __attribute__((section(".scratch_x"))) uart_tx_data; // 送信データバッファ(Z80からPicoへ: 1バイト)
static volatile uint8_t __attribute__((section(".scratch_x"))) uart_rx_data; // 受信データバッファ(PicoからZ80へ: 1バイト)
static volatile bool __attribute__((section(".scratch_x"))) uart_tx_ready; // 送信可フラグ (true=Ready, false=Busy)
static volatile bool __attribute__((section(".scratch_x"))) uart_rx_ready; // 受信完了フラグ (true=Ready, false=Empty)
static volatile bool exit_flag = false;
static volatile bool emu_flg = false;  
static absolute_time_t start_time;

#define AD0_7_SHIFT 16
#define AD0_7_MASK  (0xFFu << AD0_7_SHIFT)   // GPIO16-23
#define PIN_A0      16

#define AD8_15_SHIFT 8
#define AD8_15_MASK  (0xFFu << AD8_15_SHIFT)  // GPIO8-15

#define ASTB_MASK   (1u << PIN_ASTB)
#define IO_M_MASK   (1u << PIN_IO_M)
#define RD_MASK     (1u << PIN_RD)
#define WR_MASK     (1u << PIN_WR)
#define READY_MASK  (1u << PIN_READY)
#define UBE_MASK    (1u << PIN_UBE)
#define A0_MASK     (1u << PIN_A0)


// Fast direct SIO register access (bypassing SDK for speed)
// Always inline for maximum speed in hot path
static inline __attribute__((always_inline)) void drive_data_l_fast(uint8_t data) {
    uint32_t bits = (uint32_t)data << AD0_7_SHIFT;
    sio_hw->gpio_out = (sio_hw->gpio_out & ~AD0_7_MASK) | bits;
    sio_hw->gpio_oe_set = AD0_7_MASK;
}

static inline __attribute__((always_inline)) void drive_data_h_fast(uint8_t data) {
    uint32_t bits = (uint32_t)data << AD8_15_SHIFT;
    sio_hw->gpio_out = (sio_hw->gpio_out & ~AD8_15_MASK) | bits;
    sio_hw->gpio_oe_set = AD8_15_MASK;
}

static inline __attribute__((always_inline)) void release_data_l_bus_fast(void) {
    sio_hw->gpio_oe_clr = AD0_7_MASK;
}
static inline __attribute__((always_inline)) void release_data_h_bus_fast(void) {
    sio_hw->gpio_oe_clr = AD8_15_MASK;
}

static inline __attribute__((always_inline)) uint32_t read_gpio_all(void) {
    return sio_hw->gpio_in;
}

static inline __attribute__((always_inline)) void wait_on_fast(void) {
    sio_hw->gpio_clr = READY_MASK;   // READY=0 → assert WAIT
}

static inline __attribute__((always_inline)) void wait_off_fast(void) {
    sio_hw->gpio_set = READY_MASK;   // READY=1 → deassert WAIT (normal)
}

void __time_critical_func(busemu)(void) {
    printf("バスエミュレーション開始...\n");
    const uint32_t RDWR_MASK = (RD_MASK | WR_MASK);
    uint32_t accs_count = 0;  // デバッグ用
    emu_flg = true;
    while (true) {
        while (!(read_gpio_all() & ASTB_MASK)) {}  // Wait for ASTB high (address phase)
        uint32_t gpio_a = read_gpio_all();         // Capture address low (AD0-7), high (A8-15), and IO/M#
        bool io_m = (gpio_a & IO_M_MASK);
        wait_on_fast();  // WAIT
        while ((read_gpio_all() & RDWR_MASK) == RDWR_MASK) {}
        uint32_t gpio = read_gpio_all();
//        uint16_t ad = ((gpio_a & AD8_15_MASK)) | ((gpio_a >> AD0_7_SHIFT) & 0xFFu);
        uint16_t ad = ((gpio_a & AD8_15_MASK)) | ((gpio_a >> AD0_7_SHIFT) & 0xFEu); // A1-A15
        uint8_t a0 = (gpio_a & A0_MASK) ? 1: 0; // A0
        uint8_t datl = 0, dath = 0;
        bool ube = (gpio & UBE_MASK);
        bool rd = (gpio & RD_MASK);
        bool wr = (gpio & WR_MASK);
        if (io_m != 0) {                // IO_M !=0 Memory access
            if (rd == 0) {              // MEM-READ: drive data bus
                if (a0 == 0) {
                    datl = memory[ad];
                    drive_data_l_fast(datl);
                }
                if (ube == 0) {
                    dath = memory[ad + 1];
                    drive_data_h_fast(dath);
                }
            } else {                    // MEM-WRITE: sample data bus
                if (ad < 0x2000) {          // RAM 0000-1FFF 
                    if (a0 == 0) {
                        datl = (gpio >> AD0_7_SHIFT) & 0xFFu;
                        memory[ad] = datl;
                    }
                    if (ube == 0) {
                        dath = (gpio >> AD8_15_SHIFT) & 0xFFu;
                        memory[ad + 1] = dath;
                    }
                }
            }
        } else {                // I/O access
            datl = 0;
            dath = 0;
            uint16_t ioad = ad + a0;
            if (rd == 0) {             // I/O-READ
                if (ioad == USARTD) {         // USARTD： 0x0000
                    datl = uart_rx_ready ? uart_rx_data : 0;
                    uart_rx_ready = false;  // consume the char
                } else if (ioad == USARTC) {   // USARTC: 0x0001
                    dath = uart_rx_ready ? 0x02 : 0x00;  // RDRF
                    if (uart_tx_ready) {
                        dath |= 0x01;   // TDRE set
                    }
                }
                if (a0 == 0) drive_data_l_fast(datl);
                if (ube == 0) drive_data_h_fast(dath);
            } else {                    // I/O-WRITE
                datl = (gpio >> AD0_7_SHIFT) & 0xFFu;
                dath = (gpio >> AD8_15_SHIFT) & 0xFFu;
                if (ioad == USARTD) {  // USARTD： 0x0000
                    if (uart_tx_ready) {
                        uart_tx_data = datl;
                        uart_tx_ready = false;
                    }
                }
            }
        }
//        printf("%06d: A:%04X D:%02X-%02X IO:%d RD:%d WR:%d UB:%d A0:%d\n", 
//            ++accs_count, ad + a0, dath, datl, io_m, rd, wr, ube, a0);
        wait_off_fast();  // WAIT OFF
        // Wait for RD and WR both deasserted (high) - direct SIO, tight loop
        while ((read_gpio_all() & (RDWR_MASK)) != (RDWR_MASK)) {}
        if (rd == 0) {  // Return AD bus to input after read cycle
            if (a0 == 0) release_data_l_bus_fast();
            if (ube == 0) release_data_h_bus_fast();    
//            release_data_bus_fast();
       }
        if (exit_flag) {
            break;  
        }
    }
    emu_flg = false;
}



//
// --- UART Task (Core 0) ---
//
void uart_task(void) {
  printf("task UART start..\n\n");
  while (true) {
    // 送信処理: (Z80 -> USB) Z80がデータを書き込んで Busy になったら実行
    if (!uart_tx_ready) {
      if (tud_cdc_connected() && tud_cdc_write_available() > 0) {
        putchar(uart_tx_data);
        uart_tx_ready = true; // 送信完了（readyに戻す）
      }
    }
    // 受信処理(US->Z80) RX Readyがfalseの場合のみ入力をチェック
    if (!uart_rx_ready) {
      int c = getchar_timeout_us(0);
      if (c != PICO_ERROR_TIMEOUT) {
        if (c == 0x1C) { // Ctrl-\で終了
          break;
        }
        uart_rx_data = (uint8_t)c;
        uart_rx_ready = true;
      }
    }
#if 0
    // Timeout after ~120s
    int64_t elapsed_ms = absolute_time_diff_us(start_time, get_absolute_time()) / 1000;
    if (elapsed_ms > 5000) {
        break;
    }
#endif
    sleep_us(500); // 500us待機（CPU負荷を下げるため）
  }    
  gpio_put(PIN_RESET, 1);
  printf("RESET-ON\n");
  sleep_ms(500);
  exit_flag = true;
  printf("exit_flal-ON\n");
}



int main() {
    uint32_t target_khz = TARGET_SYS_CLK_KHZ;
    vreg_set_voltage(VREG_VOLTAGE_1_30);
    sleep_ms(5);  // wait for voltage to stabilize
    bool clock_ok = set_sys_clock_khz(target_khz, true);

    stdio_init_all();
    init_pins();
    init_clk();

    sleep_ms(3000);
    printf("EMUZ80_RP2040_MEZV20(V30) - 0.01\n");
    printf("hit-any-key\n");
    while (getchar_timeout_us(0) == PICO_ERROR_TIMEOUT) {
        tight_loop_contents();  // yield a bit
    }
    printf("RESET-ON\n");

    // 実際に設定された周波数を計算して表示（理論値）。実際の出力周波数は MHz で表示。
    uint32_t sys_clk = clock_get_hz(clk_sys);
    uint32_t target = V30_CLK_HZ;
    if (target == 0) target = 1;

    uint32_t period = (sys_clk + (target / 2)) / target;
    uint16_t wrap;
    float div;
    if (period > 65536) {
        div = (float)period / 65536.0f;
        wrap = 65535;
    } else {
        div = 1.0f;
        wrap = (uint16_t)(period - 1);
    }
    if (div < 1.0f) div = 1.0f;
    if (div > 255.9375f) div = 255.9375f;
    if (wrap < 1) wrap = 1;

    float actual_mhz = (float)sys_clk / ((wrap + 1) * div) / 1000000.0f;
    printf("CLK-ON: target=%.6f MHz, actual≈%.6f MHz (wrap=%u, div=%.2f)\n",
           target / 1000000.0f, actual_mhz, wrap, div);
 
    // Load binaries into memory
    // memcpy(memory + 0xFFF0, bin_fff0, sizeof(bin_fff0));

    // 元の Python にあるテスト用プログラム（どれか1つを選択して有効化）
    // memcpy(memory + 0x0500, bin_0500,  sizeof(bin_0500));   // シンプル無限ループ (EB FE)
    // memcpy(memory + 0x0500, bin2_0500, sizeof(bin2_0500));  // 0x8000h をインクリメントするループ
    // memcpy(memory + 0x0500, bin3_0500, sizeof(bin3_0500));   // " Hello V20 World!" をシリアル出力するプログラム（デフォルト）

    memcpy(memory + 0x8000, rom1, ROM_SIZE);    // basic
    memcpy(memory + 0xC000, rom2, ROM_SIZE);    // unimon

    printf("Start..\n");
    // 2. 1000ms後にコールバック関数を登録する
    // 引数: (ミリ秒数, コールバック関数名, ユーザーデータポインタ, 期限超過時即実行フラグ)
    alarm_id_t alarm_id = add_alarm_in_ms(1000, my_alarm_callback, NULL, false);
    if (alarm_id < 0) {
        printf("アラームの登録に失敗しました（リソース不足など）\n");
    }

    multicore_launch_core1(busemu);
    start_time = get_absolute_time();
    uart_task();
    printf("uart_task: end.\n");
    while (!emu_flg) {
        tight_loop_contents();
    }
    printf("busemu: end.\n");
    printf("\nEND\n");

    uint slice = pwm_gpio_to_slice_num(PIN_CLK);
    pwm_set_enabled(slice, false);
    printf("PWM-OFF\n");

    while (true) {
        tight_loop_contents();
    }
    return 0;
}
