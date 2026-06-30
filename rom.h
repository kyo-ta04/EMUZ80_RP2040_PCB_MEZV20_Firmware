
/*
    rom.h
*/
#define ROM_SIZE 0x4000		//16K bytes
#define ROM1_TOP 0x8000		//ROM top address
#define ROM2_TOP 0xC000		//ROM top address


// V20 ROM equivalent, see end of this file
extern const unsigned char rom1[];	// 0x8000-0xBFFF
extern const unsigned char rom2[];	// 0xC000-0xFFFF
