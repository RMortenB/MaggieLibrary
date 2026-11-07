	section .code

; uint32_t GetClocks(void) - the CPU clock counter.

_GetClocks:
	movec.l	ccc,d0
	rts
	public	_GetClocks
