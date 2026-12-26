; Fault demonstration: terminated on the DIV line, so 1 is never printed.
        LOAD R1, 10
        LOAD R2, 0
        DIV R3, R1, R2
        PRINT 1
        HALT
