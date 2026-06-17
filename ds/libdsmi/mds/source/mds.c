/////////////////////////////////////////////////////////////////////////////////
//                                                                             //
//   mDS - Slot-2 MIDI cartridge backend for DSMI (low-level slot-2 layer)     //
//                                                                             //
//   Reads the "STDS" v2 struct that the HobbyChop/mDS RP2040 cart mirrors      //
//   into the DS Slot-2 (GBA) SRAM window at 0x0A000000, draining its MIDI      //
//   event ring. See mds.h.                                                     //
//                                                                             //
//   Slot-2 access notes (why this isn't just "read 0x0A000000"):              //
//    - The GBA SRAM bus is byte-wide and the RP2040 emulates it with PIO, so   //
//      every field is read one byte at a time (LDRB) with generous SRAM        //
//      timing (18 cycles) so the cart can settle the data lines. The DS boot   //
//      default is too fast and yields garbled/open-bus reads.                  //
//    - Something reverts EXMEMCNT between frames, so the slow timing is        //
//      re-asserted before every access burst.                                 //
//    - The cart is the single producer on the ring; we are the single         //
//      consumer with our own read cursor.                                      //
//                                                                             //
//   Licensed under LGPL, like the rest of libdsmi.                            //
//                                                                             //
/////////////////////////////////////////////////////////////////////////////////

#include "mds.h"

// --- STDS v2 mirrored struct, located at the start of the Slot-2 window ---
#define MDS_SRAM_BASE   0x0A000000u
#define MIDI_RING_LEN   16

// Field offsets within the mirrored sync_state_t.
#define OFF_MAGIC        0x00 // char[4] "STDS" (legacy "SDS!" also accepted)
#define OFF_VERSION      0x04 // u8
#define OFF_WRITE_HEAD   0x16 // u8   producer index into the ring
#define OFF_RING         0x18 // midi_event_t[16]; each event is 4 bytes:
                              //   status, data1, data2, tick_lo

static volatile u8 *const sram = (volatile u8 *)MDS_SRAM_BASE;

// Byte-wise read. `sram` is volatile, so each access is a distinct LDRB the
// compiler can't fold into a single (replicated) word load.
static inline u8 rd8(u32 off) { return sram[off]; }

static bool present = false; // a compatible cart was found
static u8   read_head = 0;   // our own consumer index into the event ring

// Own the Slot-2 (GBA) bus on the ARM9 (clear CART_ARM7 / bit 7) and set the
// generous SRAM timing the cart needs to be read reliably. The DS default is
// too fast -> garbled reads, and something reverts this between frames, so it
// is re-asserted before each access.
static inline void mds_bus_setup(void)
{
	REG_EXMEMCNT = (REG_EXMEMCNT & ~0xFF)
	             | EXMEMCNT_ROM_TIME1_10_CYCLES
	             | EXMEMCNT_ROM_TIME2_6_CYCLES
	             | EXMEMCNT_SRAM_TIME_18_CYCLES;
}

bool mds_probe(void)
{
	mds_bus_setup();

	// Retried a few times because the cart's PIO may need a moment to settle
	// after power-on / first access.
	for (int attempt = 0; attempt < 16; ++attempt) {
		char m0 = (char)rd8(OFF_MAGIC + 0);
		char m1 = (char)rd8(OFF_MAGIC + 1);
		char m2 = (char)rd8(OFF_MAGIC + 2);
		char m3 = (char)rd8(OFF_MAGIC + 3);
		// "STDS" v2 = the unified clock + MIDI-ring cart; tolerate a legacy
		// "SDS!" build too (matches the sDS reference driver).
		bool is_stds = (m0 == 'S' && m1 == 'T' && m2 == 'D' && m3 == 'S');
		bool is_sds  = (m0 == 'S' && m1 == 'D' && m2 == 'S' && m3 == '!');
		if (is_stds || is_sds) {
			// Start consuming from wherever the cart is now, so we don't
			// replay a ring full of pre-connect events as a note storm.
			read_head = rd8(OFF_WRITE_HEAD) % MIDI_RING_LEN;
			present = true;
			return true;
		}
		swiDelay(2000); // ~30us; let the PIO settle, then retry
	}

	present = false;
	return false;
}

bool mds_present(void) { return present; }

int mds_read(u8 *message, u8 *data1, u8 *data2)
{
	if (!present || message == 0 || data1 == 0 || data2 == 0)
		return 0;

	mds_bus_setup(); // SRAM_18 needed for reliable reads

	// Snapshot the producer index twice; if it changed mid-read the cart was
	// updating it, so skip this call and try again next time.
	u8 wh_a = rd8(OFF_WRITE_HEAD);
	u8 wh_b = rd8(OFF_WRITE_HEAD);
	if (wh_a != wh_b)
		return 0;

	u8 write_head = wh_a % MIDI_RING_LEN;
	if (read_head == write_head)
		return 0; // ring empty

	u32 o = OFF_RING + (u32)read_head * 4;
	*message = rd8(o + 0);
	*data1   = rd8(o + 1);
	*data2   = rd8(o + 2); // o+3 = tick_lo, unused here
	read_head = (read_head + 1) % MIDI_RING_LEN;

	return 1;
}
