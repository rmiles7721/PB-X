# FidoNet tests

| ctest | script | what |
|---|---|---|
| smoke_ftn | smoke_ftn.cpp | addresses, FTN.INI/AREAS.BBS/AKA.PRO, packets, SEEN-BY/PATH, dates, bundles, BSO |
| smoke_pbxtoss | run_toss_test.sh | toss, forwarding, netmail routing, dupes, bad mail, scan, AreaFix, TIC, hatch (packets made and read by the independent `pkt.py`) |
| smoke_pbxbink | run_bink_test.sh | two PB-X systems over binkp (binkd): mail both ways, CRAM-MD5, fileboxes, file requests, wrong password |
| interop_hpt | run_hpt_test.sh | PB-X <-> Husky hpt: hpt tosses PB-X's ZIP bundles (pktinfo checks the packets), PB-X tosses hpt's |

`interop_hpt` needs Husky built (huskylib, smapi, fidoconf, areafix, hpt from
github.com/huskyproject, each `cmake -DBUILD_SHARED_LIBS=OFF` and installed to
one prefix) and `zip`/`unzip`; then `cmake -DPBX_HUSKY_BIN=<prefix>/bin build/linux`.
