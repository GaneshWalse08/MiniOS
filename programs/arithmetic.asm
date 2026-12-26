; The four arithmetic instructions. Prints 26, 14, 120 and 3.
        LOAD R1, 20
        LOAD R2, 6
        ADD R3, R1, R2
        PRINT R3
        SUB R3, R1, R2
        PRINT R3
        MUL R3, R1, R2
        PRINT R3
        DIV R3, R1, R2          ; the remainder is dropped
        PRINT R3
        HALT
