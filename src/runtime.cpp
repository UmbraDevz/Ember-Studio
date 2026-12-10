// The Ember runtime library, written directly in assembly so that the
// compiler's output is a single self-contained .s file.
//
// Generated code calls runtime routines with an internal convention:
// arguments in %rdi, %rsi, %rdx, %rcx (as in the System V ABI), result in
// %rax, and the stack 16-byte aligned at the call. Generated code keeps no
// values in registers across calls, so routines may clobber any register
// except %rbx, %rbp and %r12-%r15. Only the target-specific part below talks
// to the C library, translating to the platform's calling convention.
//
// Data layout: arrays and strings are pointers to their first element/byte,
// with the length stored in the 8 bytes just before it. Strings are also
// NUL-terminated.

#include "runtime.hpp"

namespace ember {

namespace {

// Routines that only call other runtime routines.
const char* const kCommon = R"ASM(
# ---------------------------------------------------------------------------
# Ember runtime: portable part
# ---------------------------------------------------------------------------
	.text
__ember_oom:
	lea .Lrt_msg_oom(%rip), %rdi
	call __ember_panic

__ember_print_bool:
	push %rbp
	mov %rsp, %rbp
	lea .Lrt_true(%rip), %rax
	lea .Lrt_false(%rip), %rcx
	test %rdi, %rdi
	cmovz %rcx, %rax
	mov %rax, %rdi
	call __ember_print_str
	pop %rbp
	ret

__ember_newline:
	mov $10, %edi
	jmp __ember_print_char

# __ember_print_value(value, typecode): 0=int 1=bool 2=str n>=3: array of (n-3)
__ember_print_value:
	cmp $2, %rsi
	ja 1f
	je __ember_print_str
	cmp $1, %rsi
	je __ember_print_bool
	jmp __ember_print_int
1:	sub $3, %rsi
	jmp __ember_print_array

# __ember_print_array(array, elem_typecode): prints [a, b, c]
__ember_print_array:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	push %r12
	push %r13
	push %r14
	mov %rdi, %rbx
	mov %rsi, %r12
	xor %r13d, %r13d
	mov $91, %edi
	call __ember_print_char
1:	cmp -8(%rbx), %r13
	jge 3f
	test %r13, %r13
	jz 2f
	lea .Lrt_sep(%rip), %rdi
	call __ember_print_str
2:	mov (%rbx,%r13,8), %rdi
	mov %r12, %rsi
	call __ember_print_value
	inc %r13
	jmp 1b
3:	mov $93, %edi
	call __ember_print_char
	pop %r14
	pop %r13
	pop %r12
	pop %rbx
	pop %rbp
	ret

# __ember_array_repeat(n, fill)
__ember_array_repeat:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	push %r12
	mov %rdi, %rbx
	mov %rsi, %r12
	call __ember_alloc_array
	test %r12, %r12
	jz 2f
	xor %ecx, %ecx
1:	cmp %rbx, %rcx
	jge 2f
	mov %r12, (%rax,%rcx,8)
	inc %rcx
	jmp 1b
2:	pop %r12
	pop %rbx
	pop %rbp
	ret

# __ember_chr(c) -> one-character string
__ember_chr:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	sub $8, %rsp
	mov %rdi, %rbx
	mov $1, %edi
	call __ember_alloc_str
	mov %bl, (%rax)
	mov -8(%rbp), %rbx
	leave
	ret

# __ember_fmt_int(value, buffer_end) -> pointer to the first character.
# Writes the decimal digits of value backwards, ending just before buffer_end.
__ember_fmt_int:
	mov %rsi, %r8
	mov %rdi, %rax
	mov %rdi, %r9
	test %rax, %rax
	jns 1f
	neg %rax
1:	mov $10, %ecx
2:	xor %edx, %edx
	div %rcx
	add $48, %dl
	dec %r8
	mov %dl, (%r8)
	test %rax, %rax
	jnz 2b
	test %r9, %r9
	jns 3f
	dec %r8
	movb $45, (%r8)
3:	mov %r8, %rax
	ret
)ASM";

// Linux x86-64: System V ABI, ELF, glibc.
const char* const kLinux = R"ASM(
# ---------------------------------------------------------------------------
# Ember runtime: Linux (System V ABI, glibc)
# ---------------------------------------------------------------------------
	.text

# __ember_panic(fmt, a, b, c): flush stdout, print to stderr, exit(1)
__ember_panic:
	push %rbp
	mov %rsp, %rbp
	and $-16, %rsp
	push %r12
	push %r13
	push %r14
	push %r15
	mov %rdi, %r12
	mov %rsi, %r13
	mov %rdx, %r14
	mov %rcx, %r15
	xor %edi, %edi
	call fflush@PLT
	mov $2, %edi
	mov %r12, %rsi
	mov %r13, %rdx
	mov %r14, %rcx
	mov %r15, %r8
	xor %eax, %eax
	call dprintf@PLT
	mov $1, %edi
	call exit@PLT

__ember_exit:
	jmp exit@PLT

__ember_print_char:
	jmp putchar@PLT

# Generated code checks every array access and division, so the only way it
# can fault is by exhausting the stack through unbounded recursion. Report
# that clearly, from an alternate signal stack, instead of a bare SIGSEGV.
__ember_install_handlers:
	push %rbp
	mov %rsp, %rbp
	sub $192, %rsp
	lea __ember_altstack(%rip), %rax
	mov %rax, -32(%rbp)          # stack_t.ss_sp
	movl $0, -24(%rbp)           # stack_t.ss_flags
	movq $65536, -16(%rbp)       # stack_t.ss_size
	lea -32(%rbp), %rdi
	xor %esi, %esi
	call sigaltstack@PLT
	lea -192(%rbp), %rdi         # struct sigaction (152 bytes)
	xor %esi, %esi
	mov $152, %edx
	call memset@PLT
	lea __ember_on_segv(%rip), %rax
	mov %rax, -192(%rbp)         # sa_handler
	movl $0x08000000, -56(%rbp)  # sa_flags = SA_ONSTACK
	mov $11, %edi                # SIGSEGV
	lea -192(%rbp), %rsi
	xor %edx, %edx
	call sigaction@PLT
	leave
	ret

__ember_on_segv:
	push %rbp
	mov %rsp, %rbp
	xor %edi, %edi
	call fflush@PLT              # keep the program's output (we exit right after)
	mov $2, %edi
	lea .Lrt_msg_stack(%rip), %rsi
	mov $(.Lrt_msg_stack_end - .Lrt_msg_stack), %edx
	call write@PLT
	mov $1, %edi
	call _exit@PLT

__ember_print_int:
	push %rbp
	mov %rsp, %rbp
	mov %rdi, %rsi
	lea .Lrt_fmt_int(%rip), %rdi
	xor %eax, %eax
	call printf@PLT
	pop %rbp
	ret

__ember_print_str:
	push %rbp
	mov %rsp, %rbp
	mov -8(%rdi), %rdx
	mov $1, %esi
	mov stdout@GOTPCREL(%rip), %rcx
	mov (%rcx), %rcx
	call fwrite@PLT
	pop %rbp
	ret

__ember_read_int:
	push %rbp
	mov %rsp, %rbp
	sub $16, %rsp
	movq $0, -8(%rbp)
	lea -8(%rbp), %rsi
	lea .Lrt_fmt_int(%rip), %rdi
	xor %eax, %eax
	call scanf@PLT
	mov -8(%rbp), %rax
	leave
	ret

# __ember_alloc_array(n): zero-filled array of n 8-byte elements
__ember_alloc_array:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	sub $8, %rsp
	mov %rdi, %rbx
	lea 1(%rdi), %rdi
	mov $8, %esi
	call calloc@PLT
	test %rax, %rax
	jz __ember_oom
	mov %rbx, (%rax)
	add $8, %rax
	mov -8(%rbp), %rbx
	leave
	ret

# __ember_str_eq(a, b) -> 0/1
__ember_str_eq:
	push %rbp
	mov %rsp, %rbp
	mov -8(%rdi), %rdx
	cmp -8(%rsi), %rdx
	jne 1f
	call memcmp@PLT
	test %eax, %eax
	sete %al
	movzbl %al, %eax
	pop %rbp
	ret
1:	xor %eax, %eax
	pop %rbp
	ret

# __ember_alloc_str(len): uninitialised string of the given length
__ember_alloc_str:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	sub $8, %rsp
	mov %rdi, %rbx
	lea 9(%rdi), %rdi
	call malloc@PLT
	test %rax, %rax
	jz __ember_oom
	mov %rbx, (%rax)
	add $8, %rax
	movb $0, (%rax,%rbx)
	mov -8(%rbp), %rbx
	leave
	ret

# __ember_str_concat(a, b) -> new string a + b
__ember_str_concat:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	push %r12
	push %r13
	push %r14
	mov %rdi, %rbx
	mov %rsi, %r12
	mov -8(%rbx), %rdi
	add -8(%r12), %rdi
	call __ember_alloc_str
	mov %rax, %r13
	mov %rax, %rdi
	mov %rbx, %rsi
	mov -8(%rbx), %rdx
	call memcpy@PLT
	mov %r13, %rdi
	add -8(%rbx), %rdi
	mov %r12, %rsi
	mov -8(%r12), %rdx
	call memcpy@PLT
	mov %r13, %rax
	pop %r14
	pop %r13
	pop %r12
	pop %rbx
	pop %rbp
	ret

# __ember_int_to_string(n) -> decimal string
__ember_int_to_string:
	push %rbp
	mov %rsp, %rbp
	sub $64, %rsp                # digits in -32..-1, saved values below
	mov %rbp, %rsi
	call __ember_fmt_int
	mov %rax, -40(%rbp)
	mov %rbp, %rdi
	sub %rax, %rdi
	mov %rdi, -48(%rbp)
	call __ember_alloc_str
	mov %rax, -56(%rbp)
	mov %rax, %rdi
	mov -40(%rbp), %rsi
	mov -48(%rbp), %rdx
	call memcpy@PLT
	mov -56(%rbp), %rax
	leave
	ret

	.section .rodata
.Lrt_fmt_int:
	.string "%lld"
.Lrt_msg_stack:
	.ascii "ember: runtime error: stack overflow (unbounded recursion?)\n"
.Lrt_msg_stack_end:

	.bss
	.p2align 4
__ember_altstack:
	.zero 65536

	.section .rodata
)ASM";

// Windows x64: Microsoft ABI (arguments in %rcx, %rdx, %r8, %r9 plus 32
// bytes of caller-reserved shadow space), PE/COFF, MinGW-w64 C runtime
// (msvcrt or UCRT). Only functions exported by both CRTs are used.
const char* const kWindows = R"ASM(
# ---------------------------------------------------------------------------
# Ember runtime: Windows x64 (Microsoft ABI, MinGW-w64 CRT)
# ---------------------------------------------------------------------------
	.text

# __ember_panic(fmt, a, b, c): flush stdout, print to stderr, exit(1)
__ember_panic:
	push %rbp
	mov %rsp, %rbp
	and $-16, %rsp
	sub $48, %rsp
	mov %rdi, %r12
	mov %rsi, %r13
	mov %rdx, %r14
	mov %rcx, %r15
	xor %ecx, %ecx
	call fflush
	mov $2, %ecx
	call __acrt_iob_func         # stderr
	mov %rax, %rcx
	mov %r12, %rdx
	mov %r13, %r8
	mov %r14, %r9
	mov %r15, 32(%rsp)
	call fprintf
	mov $1, %ecx
	call exit

__ember_exit:
	push %rbp
	mov %rsp, %rbp
	sub $32, %rsp
	mov %edi, %ecx
	call exit

__ember_print_char:
	push %rbp
	mov %rsp, %rbp
	sub $32, %rsp
	movzbl %dil, %ecx
	call putchar
	leave
	ret

# Generated code checks every array access and division, so the only way it
# can fault is by exhausting the stack through unbounded recursion. A
# vectored exception handler reports that clearly; the stack guarantee
# leaves room to dispatch it, and the handler then moves to its own stack.
__ember_install_handlers:
	push %rbp
	mov %rsp, %rbp
	sub $48, %rsp
	movl $65536, -4(%rbp)
	lea -4(%rbp), %rcx
	call SetThreadStackGuarantee
	mov $1, %ecx
	lea __ember_on_exception(%rip), %rdx
	call AddVectoredExceptionHandler
	leave
	ret

# LONG handler(EXCEPTION_POINTERS*)
__ember_on_exception:
	mov (%rcx), %rax             # ExceptionRecord
	cmpl $0xC00000FD, (%rax)     # EXCEPTION_STACK_OVERFLOW
	je 1f
	xor %eax, %eax               # EXCEPTION_CONTINUE_SEARCH
	ret
1:	lea __ember_altstack_top(%rip), %rsp   # the thread stack is exhausted: never return,
	sub $32, %rsp                # so run the rest on a dedicated stack
	xor %ecx, %ecx
	call fflush                  # keep the program's output (we exit right after)
	mov $2, %ecx
	call __acrt_iob_func
	mov %rax, %rdx
	lea .Lrt_msg_stack(%rip), %rcx
	call fputs
	mov $1, %ecx
	call _exit

# __ember_write(ptr, len): fwrite to stdout
__ember_write:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	push %r12
	sub $32, %rsp
	mov %rdi, %rbx
	mov %rsi, %r12
	mov $1, %ecx
	call __acrt_iob_func         # stdout
	mov %rax, %r9
	mov %rbx, %rcx
	mov $1, %edx
	mov %r12, %r8
	call fwrite
	add $32, %rsp
	pop %r12
	pop %rbx
	pop %rbp
	ret

__ember_print_str:
	mov -8(%rdi), %rsi
	jmp __ember_write

__ember_print_int:
	push %rbp
	mov %rsp, %rbp
	sub $32, %rsp                # digits in -32..-1
	mov %rbp, %rsi
	call __ember_fmt_int
	mov %rax, %rdi
	mov %rbp, %rsi
	sub %rax, %rsi
	call __ember_write
	leave
	ret

# __ember_read_int(): skips whitespace, reads an optionally negative decimal
# integer from stdin. Returns 0 if there is none.
__ember_read_int:
	push %rbp
	mov %rsp, %rbp
	push %rbx                    # value
	push %r12                    # negative?
	push %r13                    # current character
	sub $40, %rsp
	xor %ebx, %ebx
	xor %r12d, %r12d
1:	call getchar
	cmp $32, %eax
	je 1b
	cmp $9, %eax
	jb 2f
	cmp $13, %eax
	jbe 1b                       # \t \n \v \f \r
2:	cmp $45, %eax
	jne 3f
	mov $1, %r12d
	call getchar
3:	mov %eax, %r13d
	cmp $48, %eax
	jb 4f
	cmp $57, %eax
	ja 4f
	imul $10, %rbx, %rbx
	sub $48, %eax
	add %rax, %rbx
	call getchar
	jmp 3b
4:	cmp $-1, %r13d               # give back the character that ended the number
	je 5f
	xor %ecx, %ecx
	call __acrt_iob_func         # stdin
	mov %rax, %rdx
	mov %r13d, %ecx
	call ungetc
5:	mov %rbx, %rax
	test %r12, %r12
	jz 6f
	neg %rax
6:	add $40, %rsp
	pop %r13
	pop %r12
	pop %rbx
	pop %rbp
	ret

# __ember_alloc_array(n): zero-filled array of n 8-byte elements
__ember_alloc_array:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	sub $40, %rsp
	mov %rdi, %rbx
	lea 1(%rdi), %rcx
	mov $8, %edx
	call calloc
	test %rax, %rax
	jz __ember_oom
	mov %rbx, (%rax)
	add $8, %rax
	mov -8(%rbp), %rbx
	leave
	ret

# __ember_str_eq(a, b) -> 0/1
__ember_str_eq:
	push %rbp
	mov %rsp, %rbp
	sub $32, %rsp
	mov -8(%rdi), %r8
	cmp -8(%rsi), %r8
	jne 1f
	mov %rdi, %rcx
	mov %rsi, %rdx
	call memcmp
	test %eax, %eax
	sete %al
	movzbl %al, %eax
	leave
	ret
1:	xor %eax, %eax
	leave
	ret

# __ember_alloc_str(len): uninitialised string of the given length
__ember_alloc_str:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	sub $40, %rsp
	mov %rdi, %rbx
	lea 9(%rdi), %rcx
	call malloc
	test %rax, %rax
	jz __ember_oom
	mov %rbx, (%rax)
	add $8, %rax
	movb $0, (%rax,%rbx)
	mov -8(%rbp), %rbx
	leave
	ret

# __ember_str_concat(a, b) -> new string a + b
__ember_str_concat:
	push %rbp
	mov %rsp, %rbp
	push %rbx
	push %r12
	push %r13
	push %r14
	sub $32, %rsp
	mov %rdi, %rbx
	mov %rsi, %r12
	mov -8(%rbx), %rdi
	add -8(%r12), %rdi
	call __ember_alloc_str
	mov %rax, %r13
	mov %rax, %rcx
	mov %rbx, %rdx
	mov -8(%rbx), %r8
	call memcpy
	mov %r13, %rcx
	add -8(%rbx), %rcx
	mov %r12, %rdx
	mov -8(%r12), %r8
	call memcpy
	mov %r13, %rax
	add $32, %rsp
	pop %r14
	pop %r13
	pop %r12
	pop %rbx
	pop %rbp
	ret

# __ember_int_to_string(n) -> decimal string
__ember_int_to_string:
	push %rbp
	mov %rsp, %rbp
	sub $96, %rsp                # digits in -32..-1, saved values, shadow space
	mov %rbp, %rsi
	call __ember_fmt_int
	mov %rax, -40(%rbp)
	mov %rbp, %rdi
	sub %rax, %rdi
	mov %rdi, -48(%rbp)
	call __ember_alloc_str
	mov %rax, -56(%rbp)
	mov %rax, %rcx
	mov -40(%rbp), %rdx
	mov -48(%rbp), %r8
	call memcpy
	mov -56(%rbp), %rax
	leave
	ret

	.bss
	.p2align 4
__ember_altstack:
	.zero 65536
__ember_altstack_top:

	.section .rdata,"dr"
.Lrt_msg_stack:
	.string "ember: runtime error: stack overflow (unbounded recursion?)\n"
)ASM";

// Read-only data shared by both targets (emitted into the section opened by
// the target-specific part).
const char* const kCommonData = R"ASM(.Lrt_msg_oom:
	.string "ember: runtime error: out of memory\n"
	.p2align 3
	.quad 4
.Lrt_true:
	.string "true"
	.p2align 3
	.quad 5
.Lrt_false:
	.string "false"
	.p2align 3
	.quad 2
.Lrt_sep:
	.string ", "
	.p2align 3
	.quad 0
__ember_empty:
	.quad 0
)ASM";

}  // namespace

std::string runtimeAssembly(Target target) {
    std::string out = kCommon;
    out += target == Target::Windows ? kWindows : kLinux;
    out += kCommonData;
    return out;
}

}  // namespace ember
