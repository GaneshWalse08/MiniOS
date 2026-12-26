; Protection demonstration: 4096 is just past the end of virtual memory.
        LOAD R1, 1
        STORE R1, [4092]        ; the last valid word
        STORE R1, [4096]        ; fault: the program is terminated here
        PRINT 1
        HALT
