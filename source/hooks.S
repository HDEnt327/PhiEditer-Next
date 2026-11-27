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

# The stock marker pool contains 200 entries and assumes a nonempty pool.
# When the last marker is in use, skip only additional movement markers.
.global marker_hook
marker_hook:
    pushfd
    push eax
    call marker_anchor
marker_anchor:
    pop eax
    sub eax, marker_anchor - tick_hook + 0x87000
    cmp dword ptr [eax + 0x7a82c], 0
    je no_marker
    lea ecx, [eax + 0x7a81c]
    pop eax
    popfd
    jmp 0x2439c
no_marker:
    pop eax
    popfd
    jmp 0x2461f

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
