# PBXTEST.PEX

A small PEX for testing PB-X's PEX host, built with Open Watcom (no
ProBoard SDK needed): `pexstart.asm` makes the PEX header, the function
table and one stub per ProBoard function the test calls, and
`pbxtest.c` is the test.

    wasm -q -0 -ml pexstart.asm -fo=pexstart.o
    wcc  -q -ml -0 -s -zl -zu -ecc -fo=pbxtest.obj pbxtest.c
    wlink option quiet format dos name PBXTEST.PEX file pexstart.o,pbxtest.obj

Run it with pexrun against a ProBoard directory:

| command | does |
|---------|------|
| `pexrun -d DIR PBXTEST.PEX show` | `FirstMessage` + `ShowMessage` on area 1 |
| `pexrun -d DIR PBXTEST.PEX list` | marks messages 1 and 2, `ListMarkedMessages` |
| `pexrun -d DIR PBXTEST.PEX read` | marks message 1, `ReadMarkedMessages` |
| `pexrun -d DIR PBXTEST.PEX edit` | `MsgEd`, then `PostMessage` what was written |

`edit` uses ProBoard's own choice of editor: the line editor, or for a
user with the full-screen editor flag the internal FSED (`_FSED.PEX`,
run as a PEX inside the PEX) or an external editor.
