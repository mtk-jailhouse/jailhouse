# Changes on `scarthgap` since v26.1

This file lists what changed on the branch `scarthgap` of MediaTek Jailhouse
after the release `v26.1`. The release notes of `v26.1`
([`v26.1-release-notes.md`](v26.1-release-notes.md)) describe the release
itself; their known limitations still hold on this branch unless an entry
below says otherwise. Builds of this branch report the version
`v26.1 (<n>-g<commit>)`. Each entry gives the date on which it landed.

## Fixes

- **Pin interrupts while a cell is shut down or loaded.** A cell's pin
  interrupts (EINTs) are masked when the cell is shut down, loaded or
  started again in place, so Linux's own pin interrupts keep working
  meanwhile, and a cell that is started again begins with its pin
  interrupts masked. (2026-12-15)
- **Pin interrupts after a cell fails.** After a cell fails because one of
  its CPUs faults, Linux's own pin interrupts work again without the cell
  being restarted or destroyed first. (2026-12-15)
- **Stopping a cell's CPUs.** The hypervisor keeps the priorities of its own
  interrupts on a cell's CPUs as it set them, so that it can stop the cell's
  CPUs when Linux manages the cell, for example with
  `jailhouse cell destroy`. (2026-12-15)
- **GPIO pin changes at the same time as Linux's.** A cell's change to a
  GPIO pin is no longer lost when Linux changes another pin of the same
  register at the same moment. The pin interrupt and clock gate registers
  are now handled the same way. (2026-12-15)
- **Registers that cannot be mapped.** `jailhouse enable` fails with an
  error if the hypervisor cannot map the GPIO or clock gate registers, as it
  already did for the pin interrupt and watchdog registers. (2026-12-15)
- **A cell that fails again after a restart in place** is signalled again at
  once, so the restart daemon restarts it without waiting for its next poll.
  (2026-12-15)
- **The CPUs of a failed cell idle** until the cell is loaded again or
  destroyed, instead of running at full load. (2026-12-15)
- **A cell's failure.** The hypervisor keeps its own record of whether a
  cell has failed, and its watchdog and pin interrupt handling read that
  record. (2026-12-15)
- **Address translations after memory moves.** When memory moves between
  Linux and a cell, the hypervisor completes the invalidation of the cell's
  address translations, and repeats it as Arm's errata for the Cortex-A55
  and the Cortex-A78 require. (2026-12-15)
- **Linux's interrupts after a cell is destroyed.** The interrupts that a
  cell took from Linux are given back as Linux last set them, enabled if
  Linux had enabled them, so that a Linux driver that uses one receives it
  again. This holds for the GICv3, which the Genio boards have.
  (2026-12-15)
- **The driver's PCI overlay.** If applying the driver's device-tree overlay
  fails part-way, the driver no longer frees memory twice. Such a failure
  has not been seen. (2026-12-15)

## Changes in behaviour

- **A cell fails as a whole when one of its CPUs faults.** Its other CPUs
  are parked, the failure is signalled, and the restart daemon restarts the
  cell. With `v26.1`, a cell on two CPUs went on running on the other CPU.
  (2026-12-15)
- **A CPU that does not answer.** If a CPU of a cell does not answer when
  the hypervisor stops it, the management command fails within a few
  seconds with `EBUSY` ("Device or resource busy"), and Linux keeps
  running. The hypervisor console reports
  `CPU <n> of cell "<name>" does not answer` once and
  `Cell "<name>" failed: a CPU does not answer`; the cell's CPUs park when
  they can. If the CPU does not answer later either, restart the board to
  give its CPUs back to Linux. (2026-12-15)
- **The restart daemon keeps a cell failed once it gives up**, after
  `restart_limit` restarts within `restart_window` seconds, until the cell
  has been seen running again, as `cell-restart.md` describes. With `v26.1`
  it restarted the cell again once the oldest restart had left the window.
  (2026-12-15)
- **The restart daemon checks its configuration file.** It refuses a file
  that is not owned by root or by the user that it runs as, or that its
  group or others can write, and logs why. Owned by root with mode `0644`,
  the file is accepted. (2026-12-15)
- **SMC calls that the hypervisor does not serve** are answered
  `NOT_SUPPORTED` (-1), as the SMC Calling Convention asks, instead of
  failing the cell. (2026-12-15)
- **The audio control call.** A cell other than Linux may make
  `MT8188_SIP_AUDIO_CONTROL` only with the operation that the MediaTek
  Zephyr audio driver uses, `DOMAIN_SIDEBANDS`. The call with any other
  operation is answered `NOT_SUPPORTED`, and the hypervisor console reports
  it once per cell (`Denied SiP call 0x<id> of cell "<name>"`).
  (2026-12-15)
- **Writes that a unit ignores are reported.** The hypervisor console
  reports the first of each of two kinds of a cell's writes to the GPIO, pin
  interrupt or clock gate registers that cannot change anything, per cell
  and unit:
  `<unit>: cell "<name>" writes to undescribed registers ignored (<address>)`
  or `<unit>: cell "<name>" writes only bits it does not own, ignored (<address>)`.
  The writes are still ignored. With the audio driver of MediaTek Zephyr
  `v26.1`, each time an AFE cell is created it prints one such line; it is
  harmless.
  (2026-12-15)
- **The driver names the CPU** that Linux could not take offline for a new
  cell: `jailhouse: CPU <n> could not be taken offline: <error>`, with the
  error as a number, such as `-16`.
  (2026-12-15)

## Known limitations

Open on `scarthgap`, in addition to the known limitations of `v26.1` that no
entry above changes:

- **The AFE cells must be trusted like Linux.** The AFE cells
  (`-zephyr-afe`, `-zephyr-afe-a78`, `-zephyr-afe-smp`,
  `-zephyr-afe-a78-smp`) share audio and clock hardware with Linux that
  Jailhouse does not yet mediate. A fault in the cell's software, or an
  attacker who controls it, can read and write memory outside the cell,
  including that of Linux and of the hypervisor, and can stop or disturb the
  whole system. Run in an AFE cell only software that is trusted as much as
  Linux, and use a cell without the audio front end where Zephyr must be
  isolated from Linux.
- **Isolation covers memory and granted devices, not yet Linux's
  availability.** A Zephyr cell without the audio front end is confined to
  its memory and to the devices and register fields that it is granted (for
  the AFE cells, see the bullet above), but a fault in any cell can still
  stop or disturb Linux.
- **Restart the board before Linux's audio after an AFE cell.** After an AFE
  cell has run, restart the board before you use Linux's audio through the
  audio front end again. Until the restart, do not play or record there from
  Linux, also not with Jailhouse disabled or after setting the audio power
  control back to `auto`: the board can stop and is then restarted by its
  watchdog.
