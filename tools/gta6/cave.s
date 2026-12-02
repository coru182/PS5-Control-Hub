# GTA VI (PPSA38500 v01.002.001) raw mouse aim cave, by soldsawn (https://github.com/soldsawn/ps5-gta6-rawaim, GPL-3.0).
# Hook: camLookAroundHelper::Update 0x4b97483 (13 bytes) -> jmp 0x8f6a000. src/kbm_gta6.c ships these bytes (CAVE_BYTES).
# Rebuild and compare:
#   as cave.s -o cave.o && ld -Ttext=0x8f6a000 --oformat=binary --defsym g_rawaim_state=0xe7c2100 \
#     --defsym g_camtime_ms=0xe799610 --defsym g_hook_ret=0x4b97490 cave.o -o cave.bin
.intel_syntax noprefix
.global _start
.text
_start:
    vmovups xmm0, XMMWORD PTR [rbx + 0x30]
    vmulps  xmm0, xmm0, XMMWORD PTR [rbx]
    vmovups XMMWORD PTR [rbx], xmm0

    push rax
    lea rax, [rip + g_rawaim_state]
    inc dword ptr [rax + 0x18]

    cmp dword ptr [rax + 0x00], 0x52415736
    jne .Ldone

    cmp dword ptr [rax + 0x04], 0
    je .Lsync_only

    push rcx
    mov ecx, dword ptr [rax + 0x1c]
    cmp ecx, dword ptr [rax + 0x20]
    je .Lcheck_frame
    mov dword ptr [rax + 0x20], ecx
    vmovq xmm0, qword ptr [rax + 0x08]
    vmovq qword ptr [rax + 0x10], xmm0
    vxorps xmm0, xmm0, xmm0
    vmovq qword ptr [rax + 0x28], xmm0
    pop rcx
    jmp .Ldone

.Lsync_only:
    vmovq xmm0, qword ptr [rax + 0x08]
    vmovq qword ptr [rax + 0x10], xmm0
    vxorps xmm0, xmm0, xmm0
    vmovq qword ptr [rax + 0x28], xmm0
    jmp .Ldone

.Lcheck_frame:
    mov ecx, dword ptr [rip + g_camtime_ms]
    cmp ecx, dword ptr [rax + 0x24]
    je .Lreuse_frame
    mov dword ptr [rax + 0x24], ecx
    vmovq xmm0, qword ptr [rax + 0x08]
    vmovq xmm1, qword ptr [rax + 0x10]
    vsubps xmm2, xmm0, xmm1
    vmovq qword ptr [rax + 0x10], xmm0
    vmovq qword ptr [rax + 0x28], xmm2
    jmp .Lapply

.Lreuse_frame:
    vmovq xmm2, qword ptr [rax + 0x28]

.Lapply:
    vmovups xmm0, XMMWORD PTR [rbx]
    vaddps  xmm0, xmm0, xmm2
    vmovups XMMWORD PTR [rbx], xmm0
    cmp     dword ptr [rax + 0x04], 2
    je      .Lset_active
    vptest  xmm2, xmm2
    jz      .Lpop_rcx_done
.Lset_active:
    mov     dword ptr [rbx + 0x3c0], 0x3f800000

.Lpop_rcx_done:
    pop rcx
.Ldone:
    pop rax
    jmp g_hook_ret
