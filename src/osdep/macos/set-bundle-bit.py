#!/usr/bin/env python3
"""Set the Finder's hasBundle flag in a MacBinary II file, so that the Finder
reads the application's BNDL (and shows its icons). Retro68 writes the Finder
flags as 0 and has no option for them.

usage: set-bundle-bit.py file.bin
"""
import sys

HAS_BUNDLE = 0x20	# high byte of fdFlags (0x2000)


def crc16(data):
	"""CRC-16/XMODEM of the MacBinary II header."""
	crc = 0
	for b in data:
		crc ^= b << 8
		for _ in range(8):
			crc = (crc << 1 ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
	return crc


def main():
	if len(sys.argv) != 2:
		sys.exit(__doc__)
	path = sys.argv[1]
	with open(path, 'r+b') as f:
		header = bytearray(f.read(128))
		if (len(header) != 128 or header[0] or header[74] or header[82]
		    or crc16(header[:124]) != int.from_bytes(header[124:126], 'big')):
			sys.exit('%s: not a MacBinary II file' % path)
		header[73] |= HAS_BUNDLE
		header[124:126] = crc16(header[:124]).to_bytes(2, 'big')
		f.seek(0)
		f.write(header)


if __name__ == '__main__':
	main()
