# Copyright and licence analysis

Audit date: 2026-12-23.  Scope: the V10 source reconstruction of the STM32
firmware of the Shelly Dimmer 2 (stock firmware 1.14.0), its third-party
components, the analysis artifacts and the documentation of this repository.
Evidence and per-file results: [SOURCE_PROVENANCE.md](SOURCE_PROVENANCE.md),
[FUNCTION_LICENSING.tsv](FUNCTION_LICENSING.tsv).

> **Owner's decision (2026-12-23).**  Having reviewed this assessment and its
> open questions, the repository owner decided to publish the complete
> reconstruction, including the code assessed in section 3.3 and 3.4 as not
> cleared.  This document is kept unchanged as the record of the assessment;
> statements below that such code "stays private" describe the audit's
> recommendation, not the current repository content.

> **Not legal advice.**  This is a technical and legal assessment prepared for
> the repository owner.  It is not a licence, it does not bind any court, and it
> does not establish complete legal clearance.  Where the result is
> "cleared", that means: a redistribution licence is documented, or no
> Shelly-protectable expression was identified in the code.  Before relying on
> it commercially, have it reviewed by a lawyer qualified in German / EU
> copyright law.

## 1. Legal framework

### 1.1 German Copyright Act (UrhG), §§ 69a–69e
Quoted from the official text (gesetze-im-internet.de, retrieved 2026-12-23):

* **§ 69a Abs. 1**: „Computerprogramme im Sinne dieses Gesetzes sind Programme
  in jeder Gestalt, einschließlich des Entwurfsmaterials."
* **§ 69a Abs. 2**: „Der gewährte Schutz gilt für alle Ausdrucksformen eines
  Computerprogramms. Ideen und Grundsätze, die einem Element eines
  Computerprogramms zugrunde liegen, einschließlich der den Schnittstellen
  zugrundeliegenden Ideen und Grundsätze, sind nicht geschützt."
* **§ 69a Abs. 3**: „Computerprogramme werden geschützt, wenn sie individuelle
  Werke in dem Sinne darstellen, daß sie das Ergebnis der eigenen geistigen
  Schöpfung ihres Urhebers sind. Zur Bestimmung ihrer Schutzfähigkeit sind
  keine anderen Kriterien, insbesondere nicht qualitative oder ästhetische,
  anzuwenden."
* **§ 69b Abs. 1**: rights in programs created by employees vest, for all
  economic purposes, in the employer.  The rights holder of the stock firmware
  is therefore presumably Shelly / Allterco Robotics, not individual developers.
* **§ 69c Nr. 1**: exclusive right of „die dauerhafte oder vorübergehende
  Vervielfältigung, ganz oder teilweise, eines Computerprogramms mit jedem
  Mittel und in jeder Form".
* **§ 69c Nr. 2**: „die Übersetzung, die Bearbeitung, das Arrangement und andere
  Umarbeitungen eines Computerprogramms sowie die Vervielfältigung der
  erzielten Ergebnisse. Die Rechte derjenigen, die das Programm bearbeiten,
  bleiben unberührt;"
* **§ 69c Nr. 3 / Nr. 4**: distribution in any form, and making available to
  the public (e.g. a public Git repository).
* **§ 69d Abs. 1**: acts under § 69c Nr. 1 and 2 need no consent where they are
  necessary for the intended use of the program, including error correction,
  by a person entitled to use a copy, „soweit keine besonderen vertraglichen
  Bestimmungen vorliegen".
* **§ 69d Abs. 3**: an entitled user may „das Funktionieren dieses Programms
  beobachten, untersuchen oder testen, um die einem Programmelement
  zugrundeliegenden Ideen und Grundsätze zu ermitteln", through acts of
  loading, displaying, running, transmitting or storing that the user is
  entitled to perform.
* **§ 69e Abs. 1** (decompilation): reproduction of the code or translation of
  its form needs no consent if it „unerläßlich ist, um die erforderlichen
  Informationen zur Herstellung der Interoperabilität eines unabhängig
  geschaffenen Computerprogramms mit anderen Programmen zu erhalten", and only
  for the parts of the program needed for interoperability (Nr. 3).
* **§ 69e Abs. 2**: information obtained this way may not
  „1. zu anderen Zwecken als zur Herstellung der Interoperabilität des
  unabhängig geschaffenen Programms verwendet werden,
  2. an Dritte weitergegeben werden, es sei denn, daß dies für die
  Interoperabilität des unabhängig geschaffenen Programms notwendig ist,
  3. für die Entwicklung, Herstellung oder Vermarktung eines Programms mit im
  wesentlichen ähnlicher Ausdrucksform oder für irgendwelche anderen das
  Urheberrecht verletzenden Handlungen verwendet werden."
* **§ 69e Abs. 3**: Abs. 1 and 2 must not be applied so as to prejudice the
  normal exploitation of the work or unreasonably harm the rights holder's
  legitimate interests.

### 1.2 Directive 2009/24/EC
§§ 69a–69e implement Directive 2009/24/EC
([EUR-Lex](https://eur-lex.europa.eu/eli/dir/2009/24/oj)): Art. 1 (object of
protection, ideas and principles excluded, own intellectual creation) ↔
§ 69a; Art. 4 (reproduction, translation/adaptation, distribution) ↔ § 69c;
Art. 5 (lawful user, observe/study/test) ↔ § 69d; Art. 6 (decompilation for
interoperability, with the same three restrictions on use of the information)
↔ § 69e.  *The Directive's text could not be retrieved from EUR-Lex during
this audit (empty responses); the correspondence above is stated from the
transposition structure, not re-quoted.*

### 1.3 CJEU C-406/10, SAS Institute v World Programming (2 May 2012)
Relevant holdings, stated from secondary knowledge (*the judgment text could
not be retrieved from EUR-Lex / Curia during this audit; no paragraph numbers
are given for that reason*):

1. Neither the functionality of a computer program nor the programming
   language and the format of data files used in it constitute a form of
   expression of the program protected by the Directive.
2. A licensee may, without authorisation, observe, study or test the program to
   determine its underlying ideas and principles, provided he does not infringe
   the exclusive rights of the rights holder.
3. Protected, by contrast, is the expression of the program in any form,
   including source code and object code.  Reproducing the code itself, or
   obtaining it in order to copy it, is not covered by the freedom to imitate
   functionality.

Consequence: an implementation that only reproduces **functionality**
(interfaces, protocol, data formats, behaviour) is free; one that reproduces
**code** (in any form) is not.

### 1.4 General principles relied on (from general knowledge, not re-verified here)
* Protection of a part of a work requires that the part itself expresses the
  author's own intellectual creation (CJEU C-5/08 *Infopaq*, applied to
  computer programs through Art. 1(3) of the Directive and § 69a Abs. 3).
* German case law presumes protectability for non-trivial, complex programs
  (BGH, judgment of 3 March 2005, I ZR 111/02, *Fash 2000*).
* Copyright arises by law.  The absence of an accepted licence agreement (EULA)
  removes contractual restrictions at most; it grants no right to reproduce,
  adapt or distribute (§ 69d only exempts acts needed for the intended use).

## 2. Third-party components

| Component | Licence (verified in the shipped version) | Redistribution of source | Conditions |
|---|---|---|---|
| STM32CubeF0 HAL 1.7.3 | BSD-3-Clause (`License.md`, 139 file headers) | permitted | keep copyright notice, licence text and disclaimer; no endorsement |
| CMSIS Device F0 2.3.4 | file headers BSD-3-Clause (66 of 67 files), package `License.md` Apache-2.0 | permitted under either | keep both notices; Apache-2.0 §4: licence copy, retain notices, mark modifications (none) |
| CMSIS Core 5.4.0 | Apache-2.0 (`LICENSE.txt`, SPDX headers) | permitted | as above |
| `stm32f0xx_hal_conf.h` | ST BSD-3-Clause template | permitted | ST notice retained in the file |
| libgcc / CRT (GCC 10.2.1) | GPL-3.0 + GCC Runtime Library Exception 3.1 | not redistributed (downloaded by the user) | for binaries: target code from an eligible compilation process may be conveyed "under terms of your choice" (RLE §1) |
| newlib-nano 3.3.0 | newlib licences (BSD-style, Sun fdlibm notice etc.) | not redistributed | for binaries: several newlib licences require reproducing their notices in documentation |

The open-source licences cover only the code of their own authors.  None of
them grants any right in Shelly's application code, and the GCC Runtime
Library Exception explicitly leaves the licensing of the "Independent Modules"
(here: Shelly's application) to their owner.

## 3. Assessment of the reconstructed code

### 3.1 Third-party library code (72.8 % of the image) — cleared
The library functions are not reconstructed: they are compiled from the
unmodified library sources (HAL, CMSIS) or linked from the unmodified toolchain
libraries (libgcc, newlib).  Their presence in Shelly's image does not make
them Shelly's work.  Redistribution follows their own licences (section 2).

### 3.2 CubeMX-convention hardware configuration (32 functions, 5.1 %) — cleared (assessment)
`stm32f0xx_it.c`, `stm32f0xx_hal_msp.c`, `sysmem.c` and 13 functions of
`main.c` consist only of:
* HAL API calls with configuration values (pins, clock tree, timer prescalers,
  priorities, UART parameters).  These values are board facts or functional
  parameters; under § 69a Abs. 2 and SAS (holding 1) the underlying ideas,
  interfaces and functionality are not protected;
* empty or one-line template bodies (`NMI_Handler`, `SysTick_Handler` →
  `HAL_IncTick`, IRQ handlers dispatching to the HAL) and trivial wrappers;
* the standard `_sbrk` heap pattern.

The text of these functions follows STM32CubeMX conventions; it was written
for this project, not copied from Shelly (whose source was never available).
Their form is largely dictated by the HAL API: there is little room for an
author's own intellectual creation (§ 69a Abs. 3, *Infopaq*).  Even if
Shelly's own source for these functions was CubeMX output, its expression
would be ST's generator template rather than a Shelly creation.

Residual risk: a court could regard the particular selection and combination
of configuration values as part of Shelly's protected design, or treat the
cleared functions as protected parts because they compile to identical bytes.
The assessment is that this risk is low, because the values are functional
facts and the code form is dictated by the HAL; it is documented, not
eliminated.

### 3.3 Shelly-specific application logic (65 functions + data, 21.6 %) — NOT cleared
`dimmer.c`, `uart_protocol.c`, `adc_measurement.c`, `soft_timer.c`, and
`main`, the HAL callbacks and `delay_service` in `main.c`, plus their
constants and initialised data (354 bytes).

* **The stock firmware is a protected program.**  It implements non-trivial,
  individually designed control logic (phase-cut timing, zero-cross
  qualification, calibration curve, measurement, protection, host protocol);
  protection is presumed for such programs.  The object code is protected
  "in jeder Gestalt" (§ 69a Abs. 1, 2).
* **Our source reproduces the expression, not only the functionality.**  It
  was written with the decompiled object code as guide, and its acceptance
  criterion was that every function compiles to the identical instruction
  sequence, control flow, constants and data layout.  That the C text is our
  own wording does not change this: the protected expression (the object code)
  is fully determined by it.  This is a translation of the code form / an
  adaptation within § 69c Nr. 2, and publishing it is reproduction and
  making available (§ 69c Nr. 1, 3, 4).  It is the opposite case to an
  independent implementation of the same functionality (SAS, holdings 1 and
  3), such as the open-source replacement firmware v51.x.
* **§ 69e does not cover publication.**  Decompilation is permitted only to
  obtain interoperability information for an independently created program.
  The information may not be passed on except as necessary for
  interoperability (Abs. 2 Nr. 2) and may not be used to create a program
  with substantially similar expression (Abs. 2 Nr. 3).  A byte-identical
  reconstruction is by definition such a program.
* **§ 69d does not cover publication.**  Intended use, error correction,
  observing, studying and testing are acts of the entitled user; they grant
  no right of distribution or public access.
* **The absence of an accepted EULA, and the open-source libraries, change
  nothing** (sections 1.4 and 2).

Result: no redistribution permission is established.  These files stay
private.

### 3.4 Unresolved (1 function)
`MX_ADC_Init` follows the CubeMX pattern but also stores the ADC calibration
result in Shelly-specific application state (`adc_calibration`), a design
choice of the original application.  It is withheld under the conservative
rule that no function containing Shelly-specific state or logic is published.

## 4. Other material

| Material | Assessment | Published |
|---|---|---|
| Original image (`reference/`) | Shelly's program in object code | no |
| Generated firmware binaries | byte-identical to the original image, so a copy of it | no |
| Ghidra project, REA snapshot | contain the image itself | no |
| Decompiler export, instruction tables | machine translation / reproduction of the code (§ 69c Nr. 1, 2) | no |
| `FUNCTION_LICENSING.tsv` | addresses, sizes (facts about the image), our own symbol names and our classification; no code | yes |
| Protocol documentation (`PROTOCOL.md`, component docs) | interface information: interfaces, data formats and functionality are not protected (§ 69a Abs. 2, SAS); passing it on is needed for the interoperability of the independently created ESPHome component (§ 69e Abs. 2 Nr. 2) | yes |
| Power conversion facts (`k_apparent` formula) | functional facts, no code | yes (component docs) |
| ESPHome component | independently created program; ESPHome licence (C++ GPLv3, Python MIT) | yes (own repository) |
| Tools, build scripts, linker script, tests of our own | written for this project, GPLv3 | yes, except tests of withheld functions |
| Name "Shelly" | used only descriptively to identify the compatible hardware | — |

## 5. Unresolved legal questions

1. Whether the cleared CubeMX-pattern functions (section 3.2) could be held to
   contain protected expression of Shelly because of the selection of
   configuration values, or because they compile to identical bytes.
2. Whether the decompilation-guided creation of the private reconstruction was
   itself within § 69d / § 69e.  This affects only the private work, not
   publication, which is excluded in any case (section 3.3).
3. Whether a "clean-room" rewrite of the Shelly-specific functions (a
   specification written from the reconstruction by one person, an
   implementation written from the specification by another, without the goal
   of byte identity) would be free.  It would be an independent implementation
   of functionality (SAS), but it would no longer reproduce the original image,
   so it does not meet the goal of a byte-identical reconstruction.
4. The precise licence terms Shelly attaches to its firmware downloads: none
   were found (see the search noted in LICENSES.md).
5. The legal position outside Germany / the EU (e.g. US fair use, DMCA §1201(f)
   interoperability exception) was not assessed.

## 6. Permission required from Shelly

To publish the complete reconstruction, the repository owner needs a written
licence from the rights holder (Allterco Robotics EOOD / Shelly Group, or
whoever holds the rights in the STM32 firmware of the Shelly Dimmer 2) that
grants, for the STM32 co-processor firmware of SHDM-2 version 1.14.0
(image SHA-256 `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5`):

1. the right to **translate and adapt** the program (§ 69c Nr. 2), i.e. to
   create and maintain the C source reconstruction;
2. the right to **reproduce, distribute and make publicly available** that
   source code (§ 69c Nr. 1, 3, 4), worldwide and without time limit;
3. permission to license it to third parties under the **GNU GPL version 3**
   (or another named open-source licence), including the right of recipients
   to modify it and to build and distribute firmware images from it;
4. optionally: the right to distribute the original image and the
   byte-identical binaries, and the analysis artifacts (Ghidra project,
   decompiler output);
5. optionally: a statement that use of the name "Shelly" to describe the
   compatible hardware is accepted.

A narrower alternative is a statement from Shelly that it raises no objection
to publication of the source under GPLv3; a written licence is preferable.
