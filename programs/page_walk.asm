; Write to all 16 pages of virtual memory, then read them back. Prints 120.
; Two copies need 32 pages, but physical memory has only 16 frames.
        LOAD R1, 0              ; address
        LOAD R2, 0              ; value: 0 to 15
fill:   STORE R2, [R1]
        ADD R2, R2, 1
        ADD R1, R1, 256
        CMP R1, 4096
        JNZ fill
        LOAD R1, 0
        LOAD R4, 0              ; sum
read:   LOAD R3, [R1]
        ADD R4, R4, R3
        ADD R1, R1, 256
        CMP R1, 4096
        JNZ read
        PRINT R4
        HALT
