from machine import Pin, PWM, Timer
import time

def load_to_memory(memory, data, offset):
    """memoryの指定したoffset位置にdataをコピーする"""
    memory[offset : offset + len(data)] = data


# EMUZ80_AE_RP2040 PCB + MEZV20
A8_15pins = [Pin(i, Pin.IN, Pin.PULL_DOWN) for i in range(8, 16)]
AD0_7pins = [Pin(i, Pin.IN, Pin.PULL_DOWN) for i in range(16, 24)]
IO_M_pin = Pin(0, Pin.IN)    # IO/M# H=I/O, L=Memmory
WR_Pin = Pin(1, Pin.IN)
RD_Pin = Pin(2, Pin.IN)
S_LG_Pin = Pin(3, Pin.OUT, value=1)    # S/LG# H=Small
NMI_Pin = Pin(24, Pin.OUT, value=0)    # NMI - UpEdge ON
RESET_Pin = Pin(25, Pin.OUT, value=1)  # RESET - H=ON
reset_flag = True
print("RESET-ON")
READY_Pin = Pin(26, Pin.OUT, value=1)  # READY - L=WAIT/H=NO WAIT
INT_Pin = Pin(27, Pin.OUT, value=0)    # INT - H=INT
ASTB_Pin = Pin(29, Pin.IN)             # ASTB - H=ADRS,L=DATA

# V20_CLK_Hz = 700
V20_CLK_Hz = 700
CLK_Pin = PWM(Pin(28), freq=V20_CLK_Hz, duty_u16=32768)
print("CLK-ON： ", end="")
print(f"{V20_CLK_Hz:.0f}")


# 割り込み時に実行される関数（コールバック関数）
def my_callback1(timer):
    global reset_flag
    print("RESET-OFF")
    RESET_Pin.value(0)
    reset_flag = False

# タイマーオブジェクトの作成

tim = Timer()

MEMORY_SIZE = 65536 # 64KB memory
memory = bytearray(MEMORY_SIZE)

BIN_FFF0 = bytearray([    # ---- リセット FFF0h ----
    0xFA,                  # FFF0 cli  割込み禁止
    0xEA, 0x00, 0x05, 0, 0 # FFF1 jmp far 0500h
                           # FFF6
 ])

BIN_0500 = bytearray([
    0xFA,                   # 0500: cli 割込み禁止
    0x33, 0xC0,             # 0501: xor ax,ax
    0x8E, 0xD8,             # 0503: mov ds, ax     ; DS = 0000h
    0x8E, 0xC0,             # 0505: mov es, ax     ; ES = 0000h
    0x8E, 0xD0,             # 0507: mov ss, ax     ; SS = 0000h
    0x8B, 0x26, 0xF0, 0xFF, # 0509: mov sp, 0FFF0h ; SP = FFF0h (Top of 64KB RAM)
    0xEB, 0xFE              # 050D: jmp loop       ; Loop forever
   ])

BIN2_0500 = bytearray([
    0x33, 0xC0,       # 0500: xor ax,ax
    0x8E, 0xD8,       # 0502: mov ds, ax     ; DS = 0000h
    0x8E, 0xC0,       # 0504: mov es, ax     ; ES = 0000h
    0x8E, 0xD0,       # 0506: mov ss, ax     ; SS = 0000h
    0xBC, 0xF0, 0xFF, # 0508: mov sp, 0FFF0h ; SP = FFF0h (Top of 64KB RAM)
                      # _main_loop:
    0xA0, 0x00,0x80,  # 050B:  mov al, [08000h]  ; 8000h -からALにロード
    0xFE, 0xC0,       # 050E: inc al ; AL = AL + 1
    0xA2, 0x00,0x80,  # 0510: mov [08000h], al    ; 8000hに書き戻し
    0xEB, 0xF6        # 0513: jmp _main_loop 
])

BIN3_0500 = bytearray([
    0x33, 0xC0,       # 0500: xor ax,ax
    0x8E, 0xD8,       # 0502: mov ds, ax     ; DS = 0000h
    0x8E, 0xC0,       # 0504: mov es, ax     ; ES = 0000h
    0x8E, 0xD0,       # 0506: mov ss, ax     ; SS = 0000h
    0xBC, 0xF0, 0xFF, # 0508: mov sp, #0FFF0h ; SP = FFF0h (Top of 64KB RAM)
    0xBE, 0x2D, 0x05, # 050B: mov     si, #LAB_SMSG        ; ポインタ初期化 (052Dh)
    0xE8, 0x0D, 0x00, # 050E: call    PRINT_STRING(+13)     ; 文字列出力関数の呼び出し
                      # _main_loop:
    0xEB, 0xF8,       # 0511: jmp     _main_loop          ; ここで無限ループ
                      # VEC_OUT:
    0x50,             # 0513: push    ax               ; 送信文字(al)をスタックへ退避
                      # CO0:
    0xE4, 0x01,       # 0514: in      al, 01h    ; ポート01h (ACIAC) から読込
    0xA8, 0x02,       # 0516: test    al, 02h    ; 送信バッファ空きフラグ(Bit1)確認
    0x74, 0xFA,       # 0518: jz      CO0        ; 0(準備未完了)なら待機ループ
    0x58,             # 051A: pop     ax         ; 送信文字(al)を復元
    0xE6, 0x00,       # 051B: out     00h, al    ; ポート00h (ACIAD) へ書込み
    0xC3,             # 051D: ret
                      # PRINT_STRING:
    0x8A, 0x04,       # 051E: mov     al, [si]   ; siのアドレスから1バイト読込
    0x46,             # 0520: inc     si         ; ポインタをインクリメント(si++)
    0x0A, 0xC0,       # 0521: or      al, al     ; ヌル文字(00h)かチェック
    0x74, 0x05,       # 0523: jz      PRINT_DONE ; 00hなら終了へジャンプ
    0xE8, 0xEB, 0xFF, # 0525: call    VEC_OUT    ; 1文字出力サブルーチン呼び出し
    0xEB, 0xF4,       # 0528: jmp     PRINT_STRING ; 次の文字へループ
                      # PRINT_DONE:
    0xC3,             # 052A: ret
                      # LAB_SMSG:
    0x0D, 0x0A,       # 052B: db      0Dh, 0Ah            ; 改行 (CR, LF)
    0x20, 0x48, 0x65, 0x6C, 0x6C, # 052D: db " Hello V20 World!"
    0x6F, 0x20, 0x56, 0x32, 0x30, # 0532:
    0x20, 0x57, 0x6F, 0x72, 0x6C, # 0537: 
    0x64, 0x21,                   # 053C: 
    0x0D, 0x0A, 0x00  # 053E: db      0Dh, 0Ah, 00h
])


load_to_memory(memory, BIN_FFF0, 0xFFF0)
load_to_memory(memory, BIN3_0500, 0x0500)


lin = input("hit-any-key")
print("Start..")

# タイマーの初期化（1000ms後にONE_SHOTで呼び出し）
# 引数にはミリ秒単位で時間を指定します
tim.init(mode=Timer.ONE_SHOT, period=1000, callback=my_callback1)

start_time = time.ticks_ms()

# UART
ACIAD = 0x0000
ACIAC = 0x0001

# メインループ（ブロッキングせずに動いていることを確認用）
while True:
    while ASTB_Pin.value() == 0:
        time.sleep_ms(0)
    READY_Pin.value(0)    # WAIT ON
    val_l = [pin.value() for pin in AD0_7pins]  # GPIO16-23 読取
    val_h = [pin.value() for pin in A8_15pins]  # GPIO0-15 読取
    io_m = IO_M_pin.value()
    READY_Pin.value(1)    # WAIT OFF
    while True:
        rd = RD_Pin.value()
        wr = WR_Pin.value()
        if (rd == 0) or (wr == 0):
            break
        time.sleep_ms(0)

    READY_Pin.value(0)    # WAIT
    ad_l = sum(v << i for i, v in enumerate(val_l))  # 数値に変換 
    ad_h = sum(v << i for i, v in enumerate(val_h))
    ad = (ad_h << 8) + ad_l
    if (io_m == 0):    # MEMMORY アクセス        
        if (rd == 0):        # MEMMORY-READ
            dat = memory[ad]
            for i in range(8):      # データバスに出力
                if (dat & (1 << i)):
                    AD0_7pins[i].value(1)
                else:
                    AD0_7pins[i].value(0)
                AD0_7pins[i].init(Pin.OUT)    # データバスを出力に切替え
        else:             # MEMMORY-WRITE
            val_d = [pin.value() for pin in AD0_7pins]  # GPIO16-23 読取
            dat = sum(v << i for i, v in enumerate(val_d))
            memory[ad] = dat
    else:              # I/O アクセス
        if (rd == 0):        # I/O-READ
            if (ad == ACIAD):        # ACIAD
                dat = 0x41           # ダミーデータ
            elif (ad == ACIAC):
                dat = 0x03           # 常に出力可(b1), 受信あり(b0)
            for i in range(8):      # データバスに出力
                if (dat & (1 << i)):
                    AD0_7pins[i].value(1)
                else:
                    AD0_7pins[i].value(0)
                AD0_7pins[i].init(Pin.OUT)    # データバスを出力に切替え
        else:                # I/O-WRITE
            if (ad == ACIAD):
                val_d = [pin.value() for pin in AD0_7pins]  # GPIO16-23 読取
                dat = sum(v << i for i, v in enumerate(val_d))
                # print(f"[A:{ad:04X} D:{dat:02X}]")
                print(chr(dat),end="")
            else:
                dat = 0
                
    # print(f"A:{ad:04X} D:{dat:02X} ", end="")
    # print(f"IO:{io_m:d} ", end="")
    # print(f"RD:{RD_Pin.value():d} ", end="")
    # print(f"WR:{WR_Pin.value():d}")
    READY_Pin.value(1)    # WAIT OFF
    while not((RD_Pin.value() == 1) and (WR_Pin.value() == 1)):
        time.sleep_ms(0)
    if (rd == 0):      # READ
        for i in range(8):
            AD0_7pins[i].init(Pin.IN)    # データバスを入力に戻す
    elapsed_ms = time.ticks_diff(time.ticks_ms(), start_time)
    elapsed_sec = elapsed_ms / 1000
    if elapsed_sec > 120:
        break

time.sleep(1)
print("END")
RESET_Pin.value(1)
print("RESET-ON")
CLK_Pin.deinit()
print("PWM-OFF")





