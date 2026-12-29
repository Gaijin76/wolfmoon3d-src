.386
.MODEL  flat

AREATILE equ 107
NUMAREAS equ 37

.data
extrn _draw_stride:dword

.code

;============================================================================
; void __cdecl AsmDrawWallFast(byte *vmem, int count, long z_fp, long z_step,
;                              const byte *tex, const byte *slut, int is_tall)
;============================================================================
public _AsmDrawWallFast
_AsmDrawWallFast proc near
        push    ebx
        push    esi
        push    edi
        push    ebp

        mov     ecx, [esp + 24]         ; count
        test    ecx, ecx
        jle     @@dw_done

        mov     edi, [esp + 20]         ; vmem
        mov     edx, [esp + 28]         ; z_fp
        not     edx                     ; ~(z_fp) = -1 - z_fp
        mov     ebp, [esp + 32]         ; z_step
        neg     ebp                     ; -z_step -> add edx, ebp == ~(z_fp + z_step)
        mov     esi, [esp + 36]         ; tex
        mov     ebx, [esp + 40]         ; slut (always non-NULL)
        mov     eax, [esp + 44]         ; is_tall
        test    eax, eax
        jnz     @@dw_tall

@@dw_norm:
        mov     eax, edx
        add     edx, ebp
        sar     eax, 16
        and     eax, 63
        mov     al, [esi + eax]
        mov     al, [ebx + eax]
        mov     [edi], al
        sub     edi, _draw_stride
        dec     ecx
        jnz     @@dw_norm
        jmp     @@dw_done

@@dw_tall:
        mov     eax, edx
        add     edx, ebp
        sar     eax, 16
        and     eax, 63
        jz      @@dw_r1
        cmp     eax, 63
        je      @@dw_r62
        jmp     @@dw_tdraw
@@dw_r1:
        mov     eax, 1
        jmp     @@dw_tdraw
@@dw_r62:
        mov     eax, 62
@@dw_tdraw:
        mov     al, [esi + eax]
        mov     al, [ebx + eax]
        mov     [edi], al
        sub     edi, _draw_stride
        dec     ecx
        jnz     @@dw_tall

@@dw_done:
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawWallFast endp

;============================================================================
; void __cdecl AsmDrawWallBlend(byte *vmem, int count, long z_fp, long z_step,
;                               const byte *tex, const byte *btex,
;                               const byte *slut, int is_tall,
;                               const byte *blend_lut)
;============================================================================
public _AsmDrawWallBlend
_AsmDrawWallBlend proc near
        push    ebx
        push    esi
        push    edi
        push    ebp

        mov     ecx, [esp + 24]         ; count
        test    ecx, ecx
        jle     @@dwb_done

        mov     edi, [esp + 20]         ; vmem
        mov     edx, [esp + 28]         ; z_fp
        mov     esi, [esp + 36]         ; tex
        mov     ebp, [esp + 40]         ; btex
        mov     ebx, [esp + 44]         ; slut (always non-NULL)
        mov     eax, [esp + 48]         ; is_tall
        test    eax, eax
        jnz     @@dwb_tall

@@dwb_norm:
        mov     eax, edx
        sar     eax, 16
        not     eax
        and     eax, 63
        movzx   ecx, byte ptr [esi + eax]
        shl     ecx, 8
        movzx   eax, byte ptr [ebp + eax]
        or      ecx, eax
        add     ecx, [esp + 52]         ; blend_lut
        movzx   eax, byte ptr [ecx]
        mov     al, [ebx + eax]
        mov     [edi], al
        sub     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        dec     dword ptr [esp + 24]
        jnz     @@dwb_norm
        jmp     @@dwb_done

@@dwb_tall:
        mov     eax, edx
        sar     eax, 16
        not     eax
        and     eax, 63
        jz      @@dwb_r1
        cmp     eax, 63
        je      @@dwb_r62
        jmp     @@dwb_tdraw
@@dwb_r1:
        mov     eax, 1
        jmp     @@dwb_tdraw
@@dwb_r62:
        mov     eax, 62
@@dwb_tdraw:
        movzx   ecx, byte ptr [esi + eax]
        shl     ecx, 8
        movzx   eax, byte ptr [ebp + eax]
        or      ecx, eax
        add     ecx, [esp + 52]         ; blend_lut
        movzx   eax, byte ptr [ecx]
        mov     al, [ebx + eax]
        mov     [edi], al
        sub     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        dec     dword ptr [esp + 24]
        jnz     @@dwb_tall

@@dwb_done:
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawWallBlend endp

;============================================================================
; void __cdecl AsmDrawVaultSpan(byte *vmem, int count, long z_fp, long z_step,
;                               long v_fp, long v_step, const byte *tex_base,
;                               const byte *slut, int mode)
; mode: 0 = clamp row [3..60], normal v
;       1 = tall wall row (ztop=128), normal v
;       2 = tall wall row (ztop=128), flipped v
;============================================================================
public _AsmDrawVaultSpan
_AsmDrawVaultSpan proc near
        push    ebx
        push    esi
        push    edi
        push    ebp

        mov     ecx, [esp + 24]         ; count
        test    ecx, ecx
        jle     @@vs_done

        mov     edi, [esp + 20]         ; vmem
        mov     edx, [esp + 28]         ; z_fp
        mov     ebx, [esp + 36]         ; v_fp
        mov     ebp, [esp + 48]         ; slut (always non-NULL)
        mov     eax, [esp + 52]         ; mode
        test    eax, eax
        jz      @@vs_clamp
        cmp     eax, 1
        je      @@as_norm
        jmp     @@as_flip

@@vs_clamp:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        cmp     esi, 3
        jge     @@vs_c60
        mov     esi, 3
        jmp     @@vs_px
@@vs_c60:
        cmp     esi, 60
        jle     @@vs_px
        mov     esi, 60
@@vs_px:
        add     eax, esi
        add     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@vs_clamp
        jmp     @@vs_done

@@as_norm:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        jz      @@asn_r1
        cmp     esi, 63
        je      @@asn_r62
        jmp     @@asn_px
@@asn_r1:
        mov     esi, 1
        jmp     @@asn_px
@@asn_r62:
        mov     esi, 62
@@asn_px:
        add     eax, esi
        add     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@as_norm
        jmp     @@vs_done

@@as_flip:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        xor     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        jz      @@asf_r1
        cmp     esi, 63
        je      @@asf_r62
        jmp     @@asf_px
@@asf_r1:
        mov     esi, 1
        jmp     @@asf_px
@@asf_r62:
        mov     esi, 62
@@asf_px:
        add     eax, esi
        add     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@as_flip

@@vs_done:
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawVaultSpan endp

;============================================================================
; void __cdecl AsmDrawPlaneRow(byte *dst, int row_bytes, long wx, long wy,
;                              long step4_x, long step4_y, const word *map0,
;                              byte *const *area_ftex, const byte *area_dark,
;                              const byte *lit_slut, const byte *dark_slut,
;                              const byte *cur_ftex, const byte *cur_slut)
;============================================================================
public _AsmDrawPlaneRow
_AsmDrawPlaneRow proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 12

        mov     ecx, [esp + 36]         ; row_bytes
        test    ecx, ecx
        jle     @@pr_done

        mov     edi, [esp + 32]         ; dst
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax          ; end_dst
        mov     dword ptr [esp + 0], -1 ; prev_tx
        mov     dword ptr [esp + 4], -1 ; prev_ty
        mov     edx, [esp + 40]         ; wx
        mov     ebx, [esp + 44]         ; wy
        mov     esi, [esp + 76]         ; cur_ftex
        mov     ebp, [esp + 80]         ; cur_slut

@@pr_loop:
        mov     eax, edx
        sar     eax, 16                 ; tx
        mov     ecx, ebx
        sar     ecx, 16                 ; ty
        cmp     eax, [esp + 0]
        jne     @@pr_newtile
        cmp     ecx, [esp + 4]
        jne     @@pr_newtile
@@pr_draw:
        mov     eax, edx
        shr     eax, 4
        mov     ecx, ebx
        shr     ecx, 10
        and     eax, 0fc0h
        and     ecx, 63
        or      eax, ecx
        movzx   eax, byte ptr [esi + eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        inc     edi
        add     edx, [esp + 48]         ; step4_x
        add     ebx, [esp + 52]         ; step4_y
        cmp     edi, [esp + 8]          ; end_dst
        jb      @@pr_loop
        jmp     @@pr_done

@@pr_newtile:
        mov     [esp + 0], eax          ; prev_tx = tx
        mov     [esp + 4], ecx          ; prev_ty = ty
        cmp     eax, 64
        jae     @@pr_draw
        cmp     ecx, 64
        jae     @@pr_draw
        shl     ecx, 6
        add     ecx, eax
        mov     eax, [esp + 56]         ; map0
        movzx   eax, word ptr [eax + ecx * 2]
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@pr_draw
        mov     esi, [esp + 84]         ; tile_ftex
        mov     esi, [esi + ecx * 4]
        mov     ecx, [esp + 64]         ; area_dark
        cmp     byte ptr [ecx + eax], 0
        mov     ebp, [esp + 68]         ; lit_slut
        je      @@pr_draw
        mov     ebp, [esp + 72]         ; dark_slut
        jmp     @@pr_draw

@@pr_done:
        add     esp, 12
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawPlaneRow endp

;============================================================================
; void __cdecl AsmDrawPlaneRowMip16(...) — 16x16 (256B) mipmap for mid-far rows
;============================================================================
public _AsmDrawPlaneRowMip16
_AsmDrawPlaneRowMip16 proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 12

        mov     ecx, [esp + 36]         ; row_bytes
        test    ecx, ecx
        jle     @@pm16_done

        mov     edi, [esp + 32]         ; dst
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax          ; end_dst
        mov     dword ptr [esp + 0], -1 ; prev_tx
        mov     dword ptr [esp + 4], -1 ; prev_ty
        mov     edx, [esp + 40]         ; wx
        mov     ebx, [esp + 44]         ; wy
        mov     esi, [esp + 76]         ; cur_ftex (mip16)
        mov     ebp, [esp + 80]         ; cur_slut

@@pm16_loop:
        mov     eax, edx
        sar     eax, 16                 ; tx
        mov     ecx, ebx
        sar     ecx, 16                 ; ty
        cmp     eax, [esp + 0]
        jne     @@pm16_newtile
        cmp     ecx, [esp + 4]
        jne     @@pm16_newtile
@@pm16_draw:
        mov     eax, edx
        shr     eax, 8
        mov     ecx, ebx
        shr     ecx, 12
        and     eax, 0f0h
        and     ecx, 15
        or      eax, ecx
        movzx   eax, byte ptr [esi + eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        inc     edi
        add     edx, [esp + 48]         ; step4_x
        add     ebx, [esp + 52]         ; step4_y
        cmp     edi, [esp + 8]          ; end_dst
        jb      @@pm16_loop
        jmp     @@pm16_done

@@pm16_newtile:
        mov     [esp + 0], eax
        mov     [esp + 4], ecx
        cmp     eax, 64
        jae     @@pm16_draw
        cmp     ecx, 64
        jae     @@pm16_draw
        shl     ecx, 6
        add     ecx, eax
        mov     eax, [esp + 56]         ; map0
        movzx   eax, word ptr [eax + ecx * 2]
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@pm16_draw
        mov     esi, [esp + 84]         ; tile_ftex (mip16)
        mov     esi, [esi + ecx * 4]
        mov     ecx, [esp + 64]         ; area_dark
        cmp     byte ptr [ecx + eax], 0
        mov     ebp, [esp + 68]         ; lit_slut
        je      @@pm16_draw
        mov     ebp, [esp + 72]         ; dark_slut
        jmp     @@pm16_draw

@@pm16_done:
        add     esp, 12
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawPlaneRowMip16 endp

;============================================================================
; void __cdecl AsmDrawPlaneRowMip8(...) — 8x8 (64B) mipmap for far horizon rows
;============================================================================
public _AsmDrawPlaneRowMip8
_AsmDrawPlaneRowMip8 proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 12

        mov     ecx, [esp + 36]         ; row_bytes
        test    ecx, ecx
        jle     @@pm8_done

        mov     edi, [esp + 32]         ; dst
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax          ; end_dst
        mov     dword ptr [esp + 0], -1 ; prev_tx
        mov     dword ptr [esp + 4], -1 ; prev_ty
        mov     edx, [esp + 40]         ; wx
        mov     ebx, [esp + 44]         ; wy
        mov     esi, [esp + 76]         ; cur_ftex (mip8)
        mov     ebp, [esp + 80]         ; cur_slut

@@pm8_loop:
        mov     eax, edx
        sar     eax, 16                 ; tx
        mov     ecx, ebx
        sar     ecx, 16                 ; ty
        cmp     eax, [esp + 0]
        jne     @@pm8_newtile
        cmp     ecx, [esp + 4]
        jne     @@pm8_newtile
@@pm8_draw:
        mov     eax, edx
        shr     eax, 10
        mov     ecx, ebx
        shr     ecx, 13
        and     eax, 038h
        and     ecx, 7
        or      eax, ecx
        movzx   eax, byte ptr [esi + eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        inc     edi
        add     edx, [esp + 48]         ; step4_x
        add     ebx, [esp + 52]         ; step4_y
        cmp     edi, [esp + 8]          ; end_dst
        jb      @@pm8_loop
        jmp     @@pm8_done

@@pm8_newtile:
        mov     [esp + 0], eax
        mov     [esp + 4], ecx
        cmp     eax, 64
        jae     @@pm8_draw
        cmp     ecx, 64
        jae     @@pm8_draw
        shl     ecx, 6
        add     ecx, eax
        mov     eax, [esp + 56]         ; map0
        movzx   eax, word ptr [eax + ecx * 2]
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@pm8_draw
        mov     esi, [esp + 84]         ; tile_ftex (mip8)
        mov     esi, [esi + ecx * 4]
        mov     ecx, [esp + 64]         ; area_dark
        cmp     byte ptr [ecx + eax], 0
        mov     ebp, [esp + 68]         ; lit_slut
        je      @@pm8_draw
        mov     ebp, [esp + 72]         ; dark_slut
        jmp     @@pm8_draw

@@pm8_done:
        add     esp, 12
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawPlaneRowMip8 endp

;============================================================================
; void __cdecl AsmDrawVaultSpanBlend(byte *vmem, int count, long z_fp, long z_step,
;                                    long v_fp, long v_step, const byte *tex_base,
;                                    const byte *btex_base, const byte *slut,
;                                    int mode, const byte *blend_lut)
; mode: 0 = clamp row [3..60], normal v
;       1 = tall wall row (ztop=128), normal v
;       2 = tall wall row (ztop=128), flipped v
;============================================================================
public _AsmDrawVaultSpanBlend
_AsmDrawVaultSpanBlend proc near
        push    ebx
        push    esi
        push    edi
        push    ebp

        mov     ecx, [esp + 24]         ; count
        test    ecx, ecx
        jle     @@vsb_done

        mov     edi, [esp + 20]         ; vmem
        mov     edx, [esp + 28]         ; z_fp
        mov     ebx, [esp + 36]         ; v_fp
        mov     ebp, [esp + 52]         ; slut (always non-NULL)
        mov     eax, [esp + 56]         ; mode
        test    eax, eax
        jz      @@vsb_clamp
        cmp     eax, 1
        je      @@vsb_norm
        jmp     @@vsb_flip

@@vsb_clamp:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        cmp     esi, 3
        jge     @@vsb_c60
        mov     esi, 3
        jmp     @@vsb_px
@@vsb_c60:
        cmp     esi, 60
        jle     @@vsb_px
        mov     esi, 60
@@vsb_px:
        add     esi, eax                ; tex_off
        mov     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax + esi]
        shl     eax, 8
        add     esi, [esp + 48]         ; btex_base + tex_off
        movzx   esi, byte ptr [esi]
        or      eax, esi
        add     eax, [esp + 60]         ; blend_lut
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@vsb_clamp
        jmp     @@vsb_done

@@vsb_norm:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        jz      @@vsbn_r1
        cmp     esi, 63
        je      @@vsbn_r62
        jmp     @@vsbn_px
@@vsbn_r1:
        mov     esi, 1
        jmp     @@vsbn_px
@@vsbn_r62:
        mov     esi, 62
@@vsbn_px:
        add     esi, eax                ; tex_off
        mov     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax + esi]
        shl     eax, 8
        add     esi, [esp + 48]         ; btex_base + tex_off
        movzx   esi, byte ptr [esi]
        or      eax, esi
        add     eax, [esp + 60]         ; blend_lut
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@vsb_norm
        jmp     @@vsb_done

@@vsb_flip:
        mov     eax, ebx
        sar     eax, 16
        and     eax, 63
        xor     eax, 63
        shl     eax, 6
        mov     esi, edx
        sar     esi, 16
        not     esi
        and     esi, 63
        jz      @@vsbf_r1
        cmp     esi, 63
        je      @@vsbf_r62
        jmp     @@vsbf_px
@@vsbf_r1:
        mov     esi, 1
        jmp     @@vsbf_px
@@vsbf_r62:
        mov     esi, 62
@@vsbf_px:
        add     esi, eax                ; tex_off
        mov     eax, [esp + 44]         ; tex_base
        movzx   eax, byte ptr [eax + esi]
        shl     eax, 8
        add     esi, [esp + 48]         ; btex_base + tex_off
        movzx   esi, byte ptr [esi]
        or      eax, esi
        add     eax, [esp + 60]         ; blend_lut
        movzx   eax, byte ptr [eax]
        mov     al, [ebp + eax]
        mov     [edi], al
        add     edi, _draw_stride
        add     edx, [esp + 32]         ; z_step
        add     ebx, [esp + 40]         ; v_step
        dec     ecx
        jnz     @@vsb_flip

@@vsb_done:
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmDrawVaultSpanBlend endp

;============================================================================
; int __cdecl AsmPatchPointLightSpan(
;     byte *dst, int count, long wx, long wy, long step4_x, long step4_y,
;     byte *const *tile_ptrs, const word *map0, const byte *area_dark,
;     const byte *const *luts6, const void *asm_pls, const byte *layer_pl_ok,
;     const byte *tile_pl_cnt, const byte *tile_pl_ids,
;     const byte *tile_pl_rval2, int player_dark)
; Returns 1 if completely handled in ASM, 0 if C fallback is needed.
;============================================================================
public _AsmPatchPointLightSpan
_AsmPatchPointLightSpan proc near
        push    ebx
        push    esi
        push    edi
        push    ebp
        sub     esp, 88

        mov     ecx, [esp + 112]        ; count
        test    ecx, ecx
        jle     @@pl_ok_ret

        mov     edi, [esp + 108]        ; dst
        lea     eax, [edi + ecx]
        mov     [esp + 8], eax          ; end_dst
        mov     dword ptr [esp + 0], -1 ; prev_tx
        mov     dword ptr [esp + 4], -1 ; prev_ty
        mov     dword ptr [esp + 20], 0 ; acnt
        mov     edx, [esp + 116]        ; wx
        mov     ebx, [esp + 120]        ; wy

@@pl_loop:
        mov     eax, edx
        sar     eax, 16                 ; tx
        mov     ecx, ebx
        sar     ecx, 16                 ; ty
        cmp     eax, [esp + 0]
        jne     @@pl_newtile
        cmp     ecx, [esp + 4]
        jne     @@pl_newtile

@@pl_has_acnt:
        mov     ecx, [esp + 20]         ; acnt
        test    ecx, ecx
        jz      @@pl_next

        mov     eax, edx
        sar     eax, 10
        mov     [esp + 72], eax         ; cur_x64
        mov     eax, ebx
        sar     eax, 10
        mov     [esp + 76], eax         ; cur_y64
        shl     ecx, 2
        sub     ecx, 4                  ; (acnt - 1) * 4
        xor     ebp, ebp                ; best = 0

@@pl_kloop:
        mov     esi, [esp + 24 + ecx]   ; asm_pl_t *pl
        mov     eax, [esp + 72]         ; cur_x64
        sub     eax, [esi + 0]          ; dx
        cmp     eax, -96
        jl      @@pl_knext
        cmp     eax, 96
        jg      @@pl_knext
        imul    eax, eax
        mov     [esp + 80], eax         ; dx*dx

        mov     eax, [esp + 76]         ; cur_y64
        sub     eax, [esi + 4]          ; dy
        cmp     eax, -96
        jl      @@pl_knext
        cmp     eax, 96
        jg      @@pl_knext
        imul    eax, eax
        add     eax, [esp + 80]         ; r2
        cmp     eax, [esi + 8]          ; pl->r2
        jg      @@pl_knext

        add     eax, [esi + 12]         ; d2 = r2 + pl->dz2
        mov     esi, 1
        cmp     eax, 4096
        jg      @@pl_nb
        mov     esi, 2
        cmp     eax, 1024
        jg      @@pl_nb
        mov     esi, 3
@@pl_nb:
        cmp     esi, ebp
        jle     @@pl_knext
        mov     ebp, esi
        cmp     ebp, 3
        je      @@pl_kdone
@@pl_knext:
        sub     ecx, 4
        jge     @@pl_kloop

@@pl_kdone:
        test    ebp, ebp
        jz      @@pl_next

        mov     eax, edx
        shr     eax, 4
        mov     ecx, ebx
        shr     ecx, 10
        and     eax, 0fc0h
        and     ecx, 63
        or      eax, ecx
        mov     esi, [esp + 12]         ; cur_ftex
        movzx   eax, byte ptr [esi + eax]
        mov     esi, [esp + 16]         ; cur_luts3
        mov     esi, [esi + ebp * 4 - 4]
        mov     al, [esi + eax]
        mov     [edi], al

@@pl_next:
        inc     edi
        add     edx, [esp + 124]        ; step4_x
        add     ebx, [esp + 128]        ; step4_y
        cmp     edi, [esp + 8]          ; end_dst
        jb      @@pl_loop
        jmp     @@pl_ok_ret

@@pl_newtile:
        mov     [esp + 0], eax          ; prev_tx = tx
        mov     [esp + 4], ecx          ; prev_ty = ty
        mov     dword ptr [esp + 20], 0 ; acnt = 0
        cmp     eax, 64
        jae     @@pl_next
        cmp     ecx, 64
        jae     @@pl_next

        mov     esi, eax
        shl     esi, 6
        add     esi, ecx                ; (tx << 6) + ty
        mov     ebp, [esp + 164]        ; tile_pl_rval2
        cmp     byte ptr [ebp + esi], 0
        jne     @@pl_fallback

        mov     ebp, [esp + 156]        ; tile_pl_cnt
        movzx   ebp, byte ptr [ebp + esi]
        test    ebp, ebp
        jz      @@pl_next
        cmp     ebp, 12
        ja      @@pl_fallback

        lea     esi, [esi + esi * 2]
        shl     esi, 2
        add     esi, [esp + 160]        ; &tile_pl_ids[tx][ty][0]
        mov     [esp + 84], ebp         ; tcnt_tmp
        xor     ecx, ecx
@@pl_add_loop:
        movzx   eax, byte ptr [esi + ecx] ; li
        mov     ebp, [esp + 152]        ; layer_pl_ok
        cmp     byte ptr [ebp + eax], 0
        je      @@pl_add_skip
        shl     eax, 4                  ; li * 16
        add     eax, [esp + 148]        ; &asm_pls[li]
        mov     ebp, [esp + 20]         ; acnt
        mov     [esp + 24 + ebp * 4], eax
        inc     ebp
        mov     [esp + 20], ebp
@@pl_add_skip:
        inc     ecx
        cmp     ecx, [esp + 84]
        jb      @@pl_add_loop

        cmp     dword ptr [esp + 20], 0
        je      @@pl_next

        mov     eax, [esp + 4]          ; ty
        shl     eax, 6
        add     eax, [esp + 0]          ; (ty << 6) + tx
        mov     esi, [esp + 132]        ; tile_ptrs
        mov     esi, [esi + eax * 4]
        mov     [esp + 12], esi         ; cur_ftex
        mov     esi, [esp + 136]        ; map0
        movzx   eax, word ptr [esi + eax * 2]
        mov     ecx, [esp + 144]        ; luts6
        sub     eax, AREATILE
        cmp     eax, NUMAREAS
        jae     @@pl_use_pdark
        mov     esi, [esp + 140]        ; area_dark
        cmp     byte ptr [esi + eax], 0
        je      @@pl_set_lut
        add     ecx, 12
        jmp     @@pl_set_lut
@@pl_use_pdark:
        cmp     dword ptr [esp + 168], 0 ; player_dark
        je      @@pl_set_lut
        add     ecx, 12
@@pl_set_lut:
        mov     [esp + 16], ecx         ; cur_luts3
        jmp     @@pl_has_acnt

@@pl_fallback:
        xor     eax, eax
        jmp     @@pl_ret

@@pl_ok_ret:
        mov     eax, 1
@@pl_ret:
        add     esp, 88
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret
_AsmPatchPointLightSpan endp

end
