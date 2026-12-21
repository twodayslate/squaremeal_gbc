.include "global.s"
.area _HRAM
_pcm_cursor:: .ds 1
_pcm_ring_hi:: .ds 1
_pcm_write_half:: .ds 1
_pcm_filling:: .ds 1
_pcm_phase:: .ds 1
_pcm_quiet:: .ds 1
_pcm_stream_ok:: .ds 1
_pcm_native:: .ds 1
_meal_vram_guard:: .ds 1
pcm_pair_high: .ds 1
pcm_foreground_sp: .ds 2

.area _HEADER_TIMER (ABS)
.org 0x50
jp meal_pcm_isr
.area _HOME
; With the mixer disconnected, stream two turns of unique bytes through the
; active CH3 access window. One byte of this test wave lasts 40 CPU clocks.
; A CGB exposes all sixteen bytes after the channel stops. Restricted or
; differently indexed implementations use the block-write fallback.
_pcm_detect_stream::
 xor a
 ldh (0x1a),a
 ld a,#0x80
 ldh (0x1a),a
 ld a,#0xfb
 ldh (0x1d),a
 ld b,#32
 ld d,#0x40
 ld a,#0x87
 ldh (0x1e),a
pcm_probe_write:
 ld a,d
 ldh (0x30),a
 inc d
 nop
 dec b
 jr nz,pcm_probe_write
 xor a
 ldh (0x1a),a
 ldh (_pcm_stream_ok),a
 ld c,#0x30
 ldh a,(c)
 and #15
 ld d,a
 ld b,#16
pcm_probe_verify:
 ld a,d
 and #15
 or #0x50
 ld e,a
 ldh a,(c)
 cp e
 ret nz
 inc c
 inc d
 dec b
 jr nz,pcm_probe_verify
 ld a,#1
 ldh (_pcm_stream_ok),a
 ret

_pcm_start_clock::
 di
 ldh a,(_pcm_stream_ok)
 or a
 jr z,pcm_block_clock
 ; Align the sample counter to DIV, which keeps running through OAM DMA.
 ; The timer fires early in the byte, after CH3 has latched both samples.
pcm_before_zero:
 ldh a,(0x04)
 cp #255
 jr nz,pcm_before_zero
pcm_zero:
 ldh a,(0x04)
 or a
 jr nz,pcm_zero
 ld a,#0x87
 ldh (0x1e),a
 ld a,#192
 ldh (0x06),a
 ld a,#240
 ldh (0x05),a
 ld a,#5
 jr pcm_arm
pcm_block_clock:
 ld a,#0x87
 ldh (0x1e),a
 ld a,#224
 ldh (0x05),a
 ldh (0x06),a
 ld a,#7
pcm_arm:
 ldh (0x07),a
 ldh a,(0x0f)
 and #0xfb
 ldh (0x0f),a
 ei
 ret

meal_pcm_isr:
 push af
 ldh a,(_pcm_stream_ok)
 or a
 jr z,pcm_block_tick
 push hl
 ; DIV / 4 is the index of the latched pair within this 64-byte block.
 ; On CGB an active write updates the fetched byte in RAM for its next
 ; playback, while the output continues from the APU's internal latch.
 ldh a,(0x04)
 rrca
 rrca
 and #63
 ld l,a
 ldh a,(_pcm_cursor)
 cp l
 ld a,l
 ldh (_pcm_cursor),a
 jr c,pcm_stream_byte
 jr z,pcm_stream_byte
 ldh a,(_pcm_phase)
 ldh (_pcm_write_half),a
 xor #64
 ldh (_pcm_phase),a
 call pcm_write_byte
 ldh a,(_pcm_filling)
 or a
 jr nz,pcm_stream_done
 inc a
 ldh (_pcm_filling),a
 push bc
 push de
 call pcm_fill_on_audio_stack
 pop de
 pop bc
 xor a
 ldh (_pcm_filling),a
 jr pcm_stream_done
pcm_stream_byte:
 ldh a,(_pcm_phase)
 or l
 ld l,a
 ldh a,(_pcm_ring_hi)
 ld h,a
 ld a,(hl)
 ldh (0x30),a
 set 7,l
 ldh a,(0x12)
 cp (hl)
 jr z,pcm_stream_done
 ld a,(hl)
 ldh (0x12),a
 ld a,#0x87
 ldh (0x14),a
pcm_stream_done:
 pop hl
 ; Nested calls interrupt only the WRAM mixer. Reserve the LCD-mode
 ; return guard for foreground code that can be writing VRAM.
 ldh a,(_pcm_filling)
 or a
 jr nz,pcm_stream_restore
 ldh a,(_meal_vram_guard)
 or a
 jr z,pcm_stream_restore
 WAIT_STAT
pcm_stream_restore:
 pop af
 reti
pcm_write_byte:
 or l
 ld l,a
 ldh a,(_pcm_ring_hi)
 ld h,a
 ld a,(hl)
 ldh (0x30),a
 set 7,l
 ldh a,(0x12)
 cp (hl)
 ret z
 ld a,(hl)
 ldh (0x12),a
 ld a,#0x87
 ldh (0x14),a
 ret

pcm_block_tick:
 ldh a,(_pcm_native)
 or a
 jr nz,pcm_block_phase
 ; Pulse 2's lowest-frequency duty step lasts 1.95 ms. Retrigger every
 ; 0.98 ms to keep it high even while the LCD performs its OAM transfer.
 ld a,#0x80
 ldh (0x19),a
pcm_block_phase:
 ldh a,(_pcm_phase)
 xor #1
 ldh (_pcm_phase),a
 jp z,pcm_return_af
 push hl
 push bc
 ldh a,(_pcm_ring_hi)
 ld h,a
 ldh a,(_pcm_cursor)
 ld l,a
 ld c,a
 ld b,#16
pcm_check_neutral:
 ld a,(hl+)
 cp #0x88
 jr nz,pcm_signal
 dec b
 jr nz,pcm_check_neutral
 ldh a,(_pcm_quiet)
 or a
 jp nz,pcm_advance
 ld a,#1
 jr pcm_change
pcm_signal:
 xor a
pcm_change:
 ldh (_pcm_quiet),a
 ld l,c
 ldh a,(_pcm_native)
 or a
 jr nz,pcm_load_wave
 ; Switch the mixer directly to another already-powered DAC at the
 ; upcoming sample level. CH3 is only powered down while disconnected.
 ld a,(hl)
 and #0xf0
 or #8
 ldh (0x17),a
 ld a,#0x80
 ldh (0x19),a
 ld a,#0x22
 ldh (0x25),a
pcm_load_wave:
 xor a
 ldh (0x1a),a
 ld a,(hl+)
 ldh (0x30),a
 ld a,(hl+)
 ldh (0x31),a
 ld a,(hl+)
 ldh (0x32),a
 ld a,(hl+)
 ldh (0x33),a
 ld a,(hl+)
 ldh (0x34),a
 ld a,(hl+)
 ldh (0x35),a
 ld a,(hl+)
 ldh (0x36),a
 ld a,(hl+)
 ldh (0x37),a
 ld a,(hl+)
 ldh (0x38),a
 ld a,(hl+)
 ldh (0x39),a
 ld a,(hl+)
 ldh (0x3a),a
 ld a,(hl+)
 ldh (0x3b),a
 ld a,(hl+)
 ldh (0x3c),a
 ld a,(hl+)
 ldh (0x3d),a
 ld a,(hl+)
 ldh (0x3e),a
 ld a,(hl+)
 ldh (0x3f),a
 ld a,#0x80
 ldh (0x1a),a
 ld a,#0x87
 ldh (0x1e),a
 nop
 nop
 ldh a,(_pcm_native)
 or a
 jr nz,pcm_advance
 ld a,#0x44
 ldh (0x25),a
pcm_advance:
 ld a,c
 add #16
 and #127
 ldh (_pcm_cursor),a
 and #63
 jr nz,pcm_return_bc
 ldh a,(_pcm_filling)
 or a
 jr nz,pcm_return_bc
 inc a
 ldh (_pcm_filling),a
 ld a,c
 and #64
 ldh (_pcm_write_half),a
 push de
 call pcm_fill_on_audio_stack
 pop de
 xor a
 ldh (_pcm_filling),a
pcm_return_bc:
 pop bc
 pop hl
pcm_return_af:
 ldh a,(_pcm_filling)
 or a
 jr nz,pcm_block_restore
 ldh a,(_meal_vram_guard)
 or a
 jr z,pcm_block_restore
 WAIT_STAT
pcm_block_restore:
 pop af
 reti

; This scene owns its shot array. Its unused GB Studio projectile slots
; provide a separate stack for a full mixer call and its nested interrupts.
; The filling flag protects the saved foreground SP until it is restored.
pcm_fill_on_audio_stack:
 ld (pcm_foreground_sp),sp
 ld sp,#(_projectiles + 192)
 ei
 call _pcm_produce
 di
 ldh a,(pcm_foreground_sp)
 ld l,a
 ldh a,(pcm_foreground_sp + 1)
 ld h,a
 ld sp,hl
 ret

; Each output nibble is the signed sum across all active voices plus 8.
; The maximum of eleven 4-bit voices fits in eight signed bits.
_pcm_add_samples::
 ld a,(_pcm_mix_step)
 dec a
 jp nz,pcm_sparse_add
 ld hl,#_pcm_add_src
 ld a,(hl+)
 ld d,(hl)
 ld e,a
 ld hl,#_pcm_add_dest
 ld a,(hl+)
 ld h,(hl)
 ld l,a
 ld a,(_pcm_add_count)
 ld b,a
 cp #128
 jr nz,pcm_add_tail
 ld b,#8
pcm_add_sixteen:
 .rept 16
 ld a,(de)
 inc de
 add (hl)
 ld (hl+),a
 .endm
 dec b
 jr nz,pcm_add_sixteen
 ret
pcm_add_tail:
 ld a,(de)
 inc de
 add (hl)
 ld (hl+),a
 dec b
 jr nz,pcm_add_tail
 ret

; At high voice counts the source stride is two, four or eight. Accumulate into
; contiguous signed bytes and hold each mixed level for its source span.
pcm_sparse_add:
 ld hl,#_pcm_add_dest
 ld a,(hl+)
 ld d,(hl)
 ld e,a
 ld hl,#_pcm_add_src
 ld a,(hl+)
 ld h,(hl)
 ld l,a
 ld a,(_pcm_mix_step)
 ld c,a
 ld b,#0
pcm_sparse_group:
 ld a,(_pcm_add_count)
 cp #8
 jr c,pcm_sparse_tail
 sub #8
 ld (_pcm_add_count),a
 .rept 8
 ld a,(de)
 add (hl)
 ld (de),a
 inc e
 add hl,bc
 .endm
 jr pcm_sparse_group
pcm_sparse_tail:
 or a
 ret z
 dec a
 ld (_pcm_add_count),a
 ld a,(de)
 add (hl)
 ld (de),a
 inc e
 add hl,bc
 ld a,(_pcm_add_count)
 jr pcm_sparse_tail

; Mix one signed 4-bit effect into the packed score already in the ring.
; D selects the same saturation table as the general multi-voice mixer.
_pcm_mix_pair::
 ld hl,#_pcm_output
 ld a,(hl+)
 ld b,(hl)
 ld c,a
 ld hl,#_pcm_add_src
 ld a,(hl+)
 ld h,(hl)
 ld l,a
 ldh a,(_pcm_ring_hi)
 inc a
 ld d,a
pcm_pair_next:
 ld a,(bc)
 swap a
 and #15
 sub #8
 add (hl)
 inc hl
 ld e,a
 ld a,(de)
 and #0xf0
 ldh (pcm_pair_high),a
 ld a,(bc)
 and #15
 sub #8
 add (hl)
 inc hl
 ld e,a
 ld a,(de)
 and #15
 ld e,a
 ldh a,(pcm_pair_high)
 or e
 ld (bc),a
 inc c
 ld a,c
 and #63
 jr nz,pcm_pair_next
 ret
