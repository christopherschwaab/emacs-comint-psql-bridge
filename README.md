This allows the use of sql-postgres with the mingw64 copies of psql and emacs
provided by msys2. Normally, due to the pty requirements of psql, sql-postgres
appears to produce no output. This bridge wraps psql with the windows (10+)
conpty and forwards input between emacs and psql.

To use this simply set `sql-postgres-program`, e.g. if you build the application
with mingw64 `make` and put the resulting binary in your path:

    (setq sql-postgres-program "emacs-comint-psql-pty-bridge.exe")`
    
The width and height of the conpty can be controlled with the
`EMACS_COMINT_PSQL_BRIDGE_WIDTH` and `EMACS_COMINT_PSQL_BRIDGE_HEIGHT`
environmental variables. By default, a high width and height are chosen so that
it looks more "line oriented" as one would expect within emacs.

To get raw logs of output from psql, set `EMACS_COMINT_PSQL_BRIDGE_LOG` to the
path of the log you want to write to.
