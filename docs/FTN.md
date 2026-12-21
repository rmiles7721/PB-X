# PB-X and FidoNet Technology Networks (FTN)

Plan for PB-X's FidoNet side: message bases, the kludges the BBS writes,
the tosser/scanner, the mailer, nodelists and file echoes.  FTN software
is unforgiving: other systems reject or mangle anything that is slightly
off the standard.  So every part below is built against the FTSC
documents and tested against the reference programs before it goes near
a real network.

## Reference documents

* **FTSC standards and proposals**: github.com/zoomosis/ftsc (mirror of
  ftsc.org, 2025), also at defsol.com/f_ftsc.  FTA-1004 is FTSC's own list
  of which documents are current.
* **JAM**: defsol.com/f_fdd, `jamapi.zip` (JAM.DOC, C and Pascal API).
  Terms: free for any use, the spec must be followed exactly, and every
  program that supports JAM must show this notice in its documentation and
  credits:  `JAM(mbp) - Copyright 1993 Joaquim Homrighausen, Andrew
  Milner, Mats Birch, Mats Wallin. ALL RIGHTS RESERVED.`
* **FrontDoor developer kit and EMSI/HYDRA documents**: defsol.com/f_fdd
  (fddev230.zip, fsc-0056.zip, hydrakit.zip, fsc-0046.zip, fsc-0053.zip).

## Standards PB-X follows

| Area | Document | What it covers |
|------|----------|----------------|
| Packets, stored messages | FTS-0001.016 | Type 2 packet, packed message, *.MSG header, `DateTime` (2-digit year, see below) |
| Packets | FSC-0039.004, FSC-0048.002 | Type 2+ packet header (zone/point in the header); read both, write 2+ |
| Echomail | FTS-0004.001 | AREA line, tear line, Origin, SEEN-BY, ^aPATH |
| Echomail | FSC-0093.002 | Reduced SEEN-BY lines |
| Message IDs | FTS-0009.001 | ^aMSGID / ^aREPLY (needed for dupe checking and threads) |
| Kludges | FTS-4000.001, FTS-4001.001 | Control paragraphs; INTL, FMPT, TOPT |
| Time zone | FTS-4008.002 | ^aTZUTC |
| Netmail tracking | FTS-4009.001 | ^aVia lines |
| Character set | FTS-5003.001 | ^aCHRS (CP437 2 for PB-X's own text; UTF-8 4 later) |
| Product ID | FSC-0046.005 | ^aPID |
| Flags | FSC-0053.002 | ^aFLAGS |
| Area manager | FSC-0057.003 | AreaFix/FileFix requests |
| Nodelist | FTS-5000.005, FTS-5001.006, FTS-5002.002, FTS-5004.001 | Distribution nodelist, flags and userflags (IBN, INA, ...), pointlists, DNS nodelist |
| Outbound | FTS-5005.003 | BinkleyTerm-style outbound (BSO) flow files and control |
| Mailer | FTS-1026.001 ... FTS-1030.001 | binkp/1.0, CRAM-MD5, NR mode, compression, CRC |
| Mailer (dial-up/legacy) | FTS-0006.002, FSC-0056.001, FSC-0088.001 | YooHoo, EMSI/IEMSI (EMSI only if a modem/telnet-EMSI link is ever wanted) |
| File echoes | FTS-5006.001, FSC-0087.001 | TIC files, file forwarding |

## Pieces and where they come from

| Piece | Source | Licence |
|-------|--------|---------|
| Hudson, JAM message bases | ProBoard 2.22's own code (`src/bbs/hudson.cpp`, `jam.cpp`) | GPLv3 (ProBoard) |
| Squish, *.MSG | Husky SMAPI, vendored in `src/lib/smapi` (also has JAM, used for cross-checking ProBoard's JAM code) | LGPL-2.1 |
| Tosser/scanner reference | Husky **hpt** (github.com/huskyproject/hpt) | GPLv2 or later |
| Mailer reference | **binkd** (github.com/pgul/binkd), the reference binkp implementation | GPLv2 or later (27 of 35 .c files carry "or later"; check each file before reusing code) |
| Config reference | Husky fidoconf | LGPL-2 |
| Other references | Synchronet SBBSecho / BinkIt, ENiGMA½ ftn modules | GPLv2-or-later / BSD-2 |

All of these can be used in GPLv3 PB-X.  Copied code keeps its copyright
notices, and each file's header is checked before copying.

## Order of work (Phase 5 of the roadmap)

1. **BBS side first.**  What ProBoard writes into a message must already
   be right, whoever tosses it.  2.22 writes ^aPID, FMPT/TOPT, tear line
   and Origin, and ECHOTOSS.LOG.  It does **not** write ^aMSGID/^aREPLY
   (FTS-0009), ^aTZUTC (FTS-4008) or ^aCHRS (FTS-5003); hpt and most
   modern tossers expect MSGIDs.  Add them, plus INTL for netmail, and
   check every message base type writes the same thing.
2. **External tosser and mailer, configured by PB-X.**  Run hpt and binkd
   beside PB-X (both run on Windows and Linux), with PB-X writing their
   config from its own areas and AKAs.  This gets Shadowscope on a network
   quickly with software that is already trusted.
3. **Built-in tosser/scanner** on SMAPI and ProBoard's Hudson/JAM code:
   unpack and toss packets, scan and pack, SEEN-BY/PATH, dupe checking by
   MSGID, netmail routing, AreaFix.  Tested against hpt (step 5).
4. **Built-in binkp mailer**: binkp/1.0 with CRAM-MD5, NR mode and CRC,
   BSO outbound, nodelist lookup (IBN flags), polling and answering.
   Tested against binkd.
5. **Interoperability testing before going live** (for every step):
   * A private test network on one machine: PB-X as one node, binkd + hpt
     as another (later also Mystic, Synchronet BinkIt).  Mail both ways,
     echomail and netmail, files with TIC.
   * Golden files: packets and *.MSG/Squish/JAM bases made by hpt and
     by PB-X are compared byte for byte where the standard fixes the
     bytes, and field by field where it doesn't.
   * Real nodelists (FidoNet NODELIST, fsxNet) parse without errors.
   * Only then a real link (fsxNet first: it is used to new nodes and
     testing).

## Dates

FTS-0001's `DateTime` has a **2-digit year** ("01 Jan 86"), and that is
still the standard.  PB-X writes it as the standard says and reads it with
a pivot (00-79 = 2000-2079, 80-99 = 1980-1999).  The real date also goes
into ^aTZUTC and, for JAM and Squish, into their binary date fields.
This is part of the Phase 0 date audit.

## Mystic, Synchronet and others

Their message formats only matter for import (Mystic JAM bases are
standard JAM; Synchronet's SMB is its own format, LGPL smblib).  On the
network side the standards above are what every one of them speaks.
