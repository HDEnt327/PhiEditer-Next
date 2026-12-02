.intel_syntax noprefix

# The hook runs in the chart scene timing update before mode-specific checks.
# Preserve the stock update's registers and floating-point state.
.section .entry,"ax"
.global tick_hook
tick_hook:
    pushfd
    pushad
    mov ebp, esp
    and esp, -16
    sub esp, 512
    fxsave [esp]
    call tick_anchor
tick_anchor:
    pop ebx
    sub ebx, tick_anchor - tick_hook + 0x87000
    sub esp, 12
    push ebx
    call editor_tick
    add esp, 16
    fxrstor [esp]
    mov eax, [ebx + 0x6f008]    # Replay the stock security-cookie load.
    mov [ebp + 28], eax
    mov esp, ebp
    popad
    popfd
    ret

# The original editor assumes a free marker. Skip drawing an extra marker
# when the instant-event or ranged-event marker pool is empty.
.macro guard_marker label, pool, continuation, skip
.global \label
\label:
    pushfd
    push eax
    call 1f
1:
    pop eax
    sub eax, 1b - tick_hook + 0x87000
    cmp dword ptr [eax + \pool + 0x10], 0
    je 2f
    lea ecx, [eax + \pool]
    pop eax
    popfd
    jmp \continuation
2:
    pop eax
    popfd
    jmp \skip
.endm

guard_marker marker_hook, 0x7a81c, 0x2439c, 0x2461f
guard_marker alpha_marker_hook, 0x7a81c, 0x24bd0, 0x24e5f
guard_marker speed_marker_hook, 0x7a8dc, 0x23fe3, 0x241d8
guard_marker alpha_jump_marker_hook, 0x7a8dc, 0x23ce4, 0x23ed9
guard_marker rotation_marker_hook, 0x7a81c, 0x247b4, 0x24a40

# Two instant-event loops inline the stack access.
.macro guard_inline_marker label, continuation, skip
.global \label
\label:
    pushfd
    push eax
    call 1f
1:
    pop eax
    sub eax, 1b - tick_hook + 0x87000
    cmp dword ptr [eax + 0x7a8ec], 0
    je 2f
    pop eax
    popfd
    push ecx
    lea eax, [ebp - 0x128]
    jmp \continuation
2:
    pop eax
    popfd
    jmp \skip
.endm

guard_inline_marker position_marker_hook, 0x232ed, 0x23704
guard_inline_marker direction_marker_hook, 0x238b0, 0x23be4

# Cocos2d chart keyboard callbacks receive a pointer to the key enum.
# Forward the key to our queue and then run the original callback.
.macro observe_key label, pressed, continuation
.global \label
\label:
    pushfd
    pushad
    mov eax, [esp + 40]
    mov eax, [eax]
    mov ebp, esp
    and esp, -16
    sub esp, 8
    push \pressed
    push eax
    call editor_key
    mov esp, ebp
    popad
    popfd
    push ebp
    mov ebp, esp
    sub esp, 8
    jmp \continuation
.endm

observe_key key_down_hook, 1, 0x2bc26
observe_key key_up_hook, 0, 0x2bbc6

.section .text,"ax"
.global call_scalar
call_scalar:
    # C ABI: double call_scalar(address, input, easing).
    mov eax, [esp + 4]
    movsd xmm0, [esp + 8]
    mov ecx, [esp + 16]
    call eax
    sub esp, 8
    movsd [esp], xmm0
    fld qword ptr [esp]
    add esp, 8
    ret

.global call_add_move
call_add_move:
    # MSVC LTCG ABI: ECX=line, XMM1=start, XMM2=end, XMM3=x.
    # Stack carries y, easing, and an unused vectorcall home slot.
    mov eax, [esp + 4]
    mov ecx, [esp + 8]
    movsd xmm1, [esp + 12]
    movsd xmm2, [esp + 20]
    movsd xmm3, [esp + 28]
    push 0
    push dword ptr [esp + 48]
    push dword ptr [esp + 48]
    push dword ptr [esp + 48]
    call eax
    ret

.section .note.GNU-stack,"",@progbits

.section .text,"ax"
.global call_add_alpha
call_add_alpha:
    mov eax, [esp + 4]
    mov ecx, [esp + 8]
    movsd xmm1, [esp + 12]
    movsd xmm2, [esp + 20]
    push 0
    push dword ptr [esp + 32]
    call eax
    ret

.global call_add_speed
call_add_speed:
    mov eax, [esp + 4]
    mov ecx, [esp + 8]
    movsd xmm1, [esp + 12]
    movsd xmm2, [esp + 20]
    call eax
    ret

.global call_add_rotate
call_add_rotate:
    mov eax, [esp + 4]
    mov ecx, [esp + 8]
    movsd xmm1, [esp + 12]
    movsd xmm2, [esp + 20]
    movsd xmm3, [esp + 28]
    push 0
    push dword ptr [esp + 40]
    call eax
    ret

# Preserve the stock 30-line initialization. Valid PEC records raise the count.
.section .entry,"ax"
.global line_read_hook
line_read_hook:
    call 1f
1:
    pop ecx
    sub ecx, 1b - tick_hook + 0x87000
    mov dword ptr [ecx + 0x6f8dc], 30
    mov dword ptr [ecx + line_load_error], 0
    # Keep vector allocations but discard any events from the previous scene.
    lea edx, [ecx + 0x7ab38 + 30 * 0x88]
    add ecx, 0x7ab38 + 50 * 0x88
2:
    .irp offset, 0x30, 0x3c, 0x48, 0x54, 0x60, 0x6c, 0x78
        mov eax, [edx + \offset]
        mov [edx + \offset + 4], eax
    .endr
    add edx, 0x88
    cmp edx, ecx
    jb 2b
    jmp 0x7ec0

.global line_post_read_hook
line_post_read_hook:
    pushfd
    pushad
    mov ebp, esp
    and esp, -16
    sub esp, 512
    fxsave [esp]
    call 1f
1:
    pop ebx
    sub ebx, 1b - tick_hook + 0x87000
    sub esp, 12
    push ebx
    call prepare_loaded_lines
    add esp, 16
    fxrstor [esp]
    mov ecx, [ebp + 8]          # Original scene function's EBP.
    mov eax, [ebp + 28]
    mov al, [ecx - 0x50]        # Replay both displaced loads.
    mov [ebp + 28], eax
    mov edx, [ebx + 0x7aa54]
    mov [ebp + 20], edx
    mov esp, ebp
    popad
    popfd
    ret

# Wrap the line-indexed fscanf call sites in Readin. Restore the caller's
# argument stack on success. On error skip straight to the next PEC token.
.macro scan_line_record nargs
.global scan_line_\nargs
scan_line_\nargs:
    push ebp
    mov ebp, esp
    .set arg_offset, 4 + 4 * \nargs
    .rept \nargs
        push dword ptr [ebp + arg_offset]
        .set arg_offset, arg_offset - 4
    .endr
    call 0x2890
    add esp, 4 * \nargs
    call 1f
1:
    pop ecx
    sub ecx, 1b - tick_hook + 0x87000
    cmp eax, \nargs - 2
    jne 2f
    mov edx, [ebp + 16]
    mov edx, [edx]
    cmp edx, 50
    jae 2f
    inc edx
    cmp edx, [ecx + 0x6f8dc]
    jle 3f
    mov [ecx + 0x6f8dc], edx
3:
    pop ebp
    ret
2:
    mov dword ptr [ecx + line_load_error], 1
    xor ebx, ebx       # Ignore note modifiers after a rejected note.
    pop ebp
    add esp, 4 + 4 * \nargs
    jmp 0x87fb
.endm

scan_line_record 5
scan_line_record 6
scan_line_record 7
scan_line_record 8

# A partial load may be previewed. Suppress every native PEC write so the
# original and its autosave cannot be replaced by the partial chart.
.global line_save_hook
line_save_hook:
    call 1f
1:
    pop eax
    sub eax, 1b - tick_hook + 0x87000
    cmp dword ptr [eax + line_load_error], 0
    jne 2f
    push ebp
    mov ebp, esp
    and esp, -64
    jmp 0x8886
2:
    lea ecx, [esp + 4]
    jmp 0x2ec0

# Check the completed Ctrl+digits selection against the active line count.
.global line_select_hook
line_select_hook:
    call 1f
1:
    pop ecx
    sub ecx, 1b - tick_hook + 0x87000
    cmp eax, [ecx + 0x6f8dc]
    jb 2f
    mov eax, [ecx + 0x6f924]  # Keep the previous selection.
2:
    mov [ecx + 0x6f924], eax
    jmp 0x1b5d8

# Stock first-digit branches for 3 and 4 select the digit but do not set
# the pending prefix. Arm it when at least one line in that decade exists.
.global line_prefix_hook
line_prefix_hook:
    call 1f
1:
    pop ecx
    sub ecx, 1b - tick_hook + 0x87000
    mov eax, [ecx + 0x6f924]
    imul edx, eax, 10
    cmp edx, [ecx + 0x6f8dc]
    jae 2f
    mov [ecx + 0x763a8], eax
2:
    jmp 0x1b5e2

.section .text,"ax"
.global call_add_position
call_add_position:
    mov eax, [esp + 4]
    mov ecx, [esp + 8]
    movsd xmm1, [esp + 12]
    movsd xmm2, [esp + 20]
    movsd xmm3, [esp + 28]
    call eax
    ret

.global call_add_instant_alpha
call_add_instant_alpha:
    mov eax, [esp + 4]
    mov ecx, [esp + 8]
    movsd xmm1, [esp + 12]
    push dword ptr [esp + 20]
    call eax
    ret
