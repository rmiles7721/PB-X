# pbxdos hang-up test (12-23)

SPIN.COM spins without reading keys; CARR.COM watches the carrier (FOSSIL
status) and exits 7 when it drops. T1.BAT = SPIN, COPY, CARR, COPY;
T2.BAT = CARR, COPY. run.py starts pbxdos on one end of a socket pair,
waits, hangs up, and reports the exit code.

    nasm -f bin SPIN.ASM -o C/SPIN.COM; nasm -f bin CARR.ASM -o C/CARR.COM
    python3 run.py T1.BAT 8 build/linux/src/pex/pbxdos   # SPIN stopped after -G3, both COPYs run
    python3 run.py T2.BAT 3 build/linux/src/pex/pbxdos   # CARR ends at once (7), COPY runs
