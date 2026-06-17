/////////////////////////////////////////////////////////////////////////////////
//                                                                             //
//   mDS - Slot-2 MIDI cartridge backend for DSMI                              //
//                                                                             //
//   The HobbyChop/mDS cartridge (https://github.com/HobbyChop/mDS) is a       //
//   Slot-2 (GBA Game Pak) device built on an RP2040 that mirrors a small      //
//   "STDS" v2 state struct into the GBA SRAM window at 0x0A000000. Among       //
//   other things it exposes a 16-entry ring of incoming MIDI events, which     //
//   this backend drains so the DS can receive MIDI with no WiFi and no USB.    //
//                                                                             //
//   Protocol reference: HobbyChop/mDS  src/sync_state.h                        //
//                                                                             //
//   This is the low-level slot-2 layer; libdsmi.c wraps it as the DSMI_MDS     //
//   interface (dsmi_connect_mds / dsmi_read_mds), mirroring the DSerial        //
//   backend's split between dserial.c and libdsmi.c.                           //
//                                                                             //
//   Licensed under LGPL, like the rest of libdsmi.                            //
//                                                                             //
/////////////////////////////////////////////////////////////////////////////////

#ifndef DSMI_MDS_H
#define DSMI_MDS_H

#include <nds.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Set up the slot-2 bus and probe for a compatible mDS ("STDS" v2) cart.
// Resets the read cursor to the cart's current write position so a ring full
// of pre-connect events is not replayed as a note storm.
// Returns true if a compatible cart is present.
bool mds_probe(void);

// True if the last mds_probe() found a compatible cart.
bool mds_present(void);

// Pull ONE pending MIDI event from the cart's ring into the given pointers
// (status, data1, data2). Returns 1 if an event was returned, 0 if the ring is
// empty or the read was unstable. Call repeatedly to drain the ring (this is
// the shape dsmi_read() expects).
int mds_read(u8 *message, u8 *data1, u8 *data2);

#ifdef __cplusplus
}
#endif

#endif // DSMI_MDS_H
