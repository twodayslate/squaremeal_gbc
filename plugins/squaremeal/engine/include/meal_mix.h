/* WRAM-only mixers run in the producer’s ROM bank. The timer and helpers that
 * read a switched sample bank must stay in fixed ROM. */
static void pcm_begin_sum(void) NAKED {
  __asm
 ld hl,#_pcm_output
 ld a,(hl+)
 ld h,(hl)
 ld l,a
 ld a,(_pcm_sum)
 ld e,a
 ld a,(_pcm_sum+1)
 ld d,a
 ld b,#64
pcm_unpack_score:
 ld a,(hl)
 swap a
 and #15
 sub #8
 ld (de),a
 inc de
 ld a,(hl+)
 and #15
 sub #8
 ld (de),a
 inc de
 dec b
 jr nz,pcm_unpack_score
 ret
  __endasm;
}

static void pcm_finish_sum(void) NAKED {
  __asm
 ld hl,#_pcm_sum
 ld a,(hl+)
 ld d,(hl)
 ld e,a
 ldh a,(_pcm_ring_hi)
 inc a
 ld h,a
 ldh a,(_pcm_write_half)
 ld b,a
pcm_pack_output:
 ld a,(de)
 inc de
 ld l,a
 ld a,(hl)
 and #0xf0
 ld c,a
 ld a,(de)
 inc de
 ld l,a
 ld a,(hl)
 and #15
 or c
 dec h
 ld l,b
 ld (hl),a
 inc h
 inc b
 ld a,b
 and #63
 jr nz,pcm_pack_output
 ret
  __endasm;
}

static void pcm_begin_sparse(void) NAKED {
  __asm
 ld hl,#_pcm_output
 ld a,(hl+)
 ld h,(hl)
 ld l,a
 ld a,(_pcm_sum)
 ld e,a
 ld a,(_pcm_sum+1)
 ld d,a
 ld a,(_pcm_mix_step)
 srl a
 ld c,a
 ld b,#64
 cp #1
 jr z,pcm_sparse_score
 ld b,#32
 cp #2
 jr z,pcm_sparse_score
 ld b,#16
pcm_sparse_score:
 ; Average the high and low nibbles to retain quiet score detail.
 ld a,(hl)
 swap a
 and #15
 push bc
 ld c,a
 ld a,(hl+)
 and #15
 add c
 pop bc
 srl a
 sub #8
 ld (de),a
 inc e
 bit 0,c
 jr nz,pcm_sparse_score_next
 inc hl
 bit 2,c
 jr z,pcm_sparse_score_next
 inc hl
 inc hl
pcm_sparse_score_next:
 dec b
 jr nz,pcm_sparse_score
 ret
  __endasm;
}

static void pcm_finish_sparse(void) NAKED {
  __asm
 ld hl,#_pcm_sum
 ld a,(hl+)
 ld d,(hl)
 ld e,a
 ldh a,(_pcm_ring_hi)
 inc a
 ld h,a
 ldh a,(_pcm_write_half)
 ld b,a
 ld a,(_pcm_mix_step)
 ld c,a
pcm_sparse_output:
 ld a,(de)
 inc e
 ld l,a
 ld a,(hl)
 dec h
 ld l,b
 ld (hl+),a
 bit 1,c
 jr nz,pcm_sparse_advance
 ld (hl+),a
 bit 3,c
 jr z,pcm_sparse_advance
 ld (hl+),a
 ld (hl+),a
pcm_sparse_advance:
 ld b,l
 inc h
 ld a,b
 and #63
 jr nz,pcm_sparse_output
 ret
  __endasm;
}

