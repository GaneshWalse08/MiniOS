; Factorial of 5 with a loop, kept in data memory. Prints 120.
        LOAD R1, 5              ; counter
        LOAD R2, 1
        STORE R2, [0]           ; result = 1
loop:   LOAD R2, [0]
        MUL R2, R2, R1
        STORE R2, [0]           ; result = result * counter
        SUB R1, R1, 1           ; sets the zero flag at 0
        JNZ loop
        LOAD R3, [0]
        PRINT R3
        HALT
