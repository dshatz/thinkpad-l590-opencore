/*
 * Raise the MMIO copy of the package power limits (MCHBAR + 0x59A0) on the ThinkPad L590.
 *
 * The CPU obeys the LOWER of the MSR (0x610) and MMIO power limits. Firmware leaves the
 * MMIO PL1 at ~15 W, so raising the MSR with VoltageShift alone has no lasting effect.
 * This sets MMIO PL1/PL2 to 44 W at boot so the MSR (VoltageShift) becomes the real knob:
 *     voltageshift power <PL1> <PL2>
 *
 * Safety:
 *  - MCHBAR base is read from the host bridge (PCI 0:0.0 offset 0x48), not hard-coded.
 *  - Skips if MCHBAR is disabled, above 4 GB, or the register's lock bit (63) is set.
 *  - Only runs under macOS (_OSI "Darwin").
 *  - Keeps the time window and clamp bits; only power values + enable bits change.
 */
DefinitionBlock ("", "SSDT", 2, "hack", "PLMMIO", 0x00000000)
{
    External (_SB_.PCI0, DeviceObj)

    Scope (_SB.PCI0)
    {
        /* Host bridge config space: MCHBAR register (64-bit) at 0x48. */
        OperationRegion (XHBR, PCI_Config, 0x48, 0x08)
        Field (XHBR, DWordAcc, NoLock, Preserve)
        {
            XMBL,   32,
            XMBH,   32
        }
    }

    Device (_SB.PLFX)
    {
        Name (_HID, "PLFX0000")
        Name (DONE, Zero)   /* 1 = written, 2 = locked, 3 = MCHBAR unusable */

        Method (_STA, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                Return (0x0B)
            }
            Return (Zero)
        }

        Method (_INI, 0, Serialized)
        {
            If (!_OSI ("Darwin"))
            {
                Return (Zero)
            }

            Local0 = \_SB.PCI0.XMBL
            If (((Local0 & One) == Zero) || (\_SB.PCI0.XMBH != Zero))
            {
                DONE = 0x03
                Return (Zero)
            }

            Local0 = ((Local0 & 0xFFFF8000) + 0x59A0)
            OperationRegion (MPLR, SystemMemory, Local0, 0x08)
            Field (MPLR, DWordAcc, NoLock, Preserve)
            {
                PLLO,   32,     /* PL1: [14:0] power (1/8 W), [15] enable, [16] clamp, [23:17] time */
                PLHI,   32      /* PL2: [14:0] power (1/8 W), [15] enable, ... [31] LOCK */
            }

            Local1 = PLHI
            If (Local1 & 0x80000000)
            {
                DONE = 0x02
                Return (Zero)
            }

            /* 44 W = 352 = 0x160 in 1/8 W units; set enable bit 15. */
            PLLO = ((PLLO & 0xFFFF0000) | 0x8160)
            PLHI = ((Local1 & 0xFFFF0000) | 0x8160)
            DONE = One
            Return (Zero)
        }
    }
}
