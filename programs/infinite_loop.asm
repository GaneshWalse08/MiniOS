; Never ends. `execute` pauses at its tick limit; use `kill` to stop it.
forever:
        ADD R1, R1, 1
        JMP forever
