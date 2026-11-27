#define _CRT_SECURE_NO_WARNINGS
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "isa.h"

/* Status Register Bit Masks */
#define STATUS_Z	(0x01)
#define STATUS_C	(0x02)

/* VM State Enum */
typedef enum VM_STATE {
	/* Normal States */
	VM_RUNNING		= 0x00,
	VM_HALTED		= 0x01,
	/* Error States */
	VM_ERR_NOPR		= 0x02, // Attempted execution without loaded program
	VM_ERR_EOF		= 0x03, // Attempted fetch beyond program memory
	VM_ERR_OPCD		= 0x04, // Encountered unimplemented/invalid opcode
	VM_ERR_OPRD		= 0x05, // Encountered invalid operand encoding
	VM_ERR_DIVZ		= 0x06,	// Attempted division by zero
	VM_ERR_ADDR		= 0x07	// Attempted jump outside program memory
} VM_STATE;

/*
Virtual CPU

reg: 16 8-bit general-purpose registers
status: status register, stores arithmetic and comparison flags
> bit 0: Z (the result was zero)
> bit 1: C (addition overflowed or subtraction required a borrow)
> bits 2-7: reserved
halted: whether the CPU has stopped execution
pc: program counter, byte offset of the next byte to fetch
*/
struct vcpu {
	uint8_t reg[16];
	uint8_t status;
	VM_STATE code;
	uint16_t pc;
};

void
vcpu_reset(struct vcpu *cpu) 
{
	memset(cpu, 0, sizeof(struct vcpu));
	cpu->code = VM_ERR_NOPR;
}

/*
Virtual Machine

cpu: virtual processor instance
ram: 256 bytes of addressable read/write memory
prog: reference to read-only program bytecode
prog_size: size of the program in bytes
fb: 16x16 monochrome display, 1 bit per pixel
in: controller button states, 1 bit per button
*/
struct vm {
	struct vcpu cpu;
	uint8_t ram[256];
	const uint8_t *prog;
	uint16_t prog_size;
	uint8_t fb[32];
	uint8_t in;
};

/* Initialize virtual machine */
void 
vm_init(struct vm *m)
{
	memset(m, 0, sizeof(struct vm));
	m->cpu.code = VM_ERR_NOPR;
}

/* Load Program into initialized virtual machine */
void
vm_load(struct vm *m,
	const uint8_t *prog,
	const uint16_t prog_size)
{
	vm_init(m);
	if (!(m->prog = prog)) {
		m->cpu.code = VM_ERR_NOPR;
		return;
	}
	m->cpu.code = VM_RUNNING;
	m->prog_size = prog_size;
}

/* 
Read one byte of program and increment pc]
Returns the current byte on success or -1 on failure
*/
int16_t
vm_fetch(struct vm *m)
{
	if (m->cpu.pc >= m->prog_size || !m->prog) return -1;
	return m->prog[m->cpu.pc++];
}

/* Macros for use within vm_step */
#define STEP_FETCH()		do { if ((o = vm_fetch(m)) == -1) goto eof; } while(0)
#define STEP_FETCH_REGS()	do { \
	STEP_FETCH(); \
	operands = (uint8_t)o; \
	rd = operands >> 4; \
	rs = operands & 0x0F; \
} while(0)
#define STEP_FETCH_REG()	do { \
	STEP_FETCH(); \
	operands = (uint8_t)o; \
	if (operands >> 4 != 0) goto oprd; \
	rd = operands & 0x0F; \
} while(0)
#define STEP_FETCH_IMM()	do { \
	STEP_FETCH_REG(); \
	STEP_FETCH(); \
	imm = (uint8_t)o; \
} while(0)
#define STEP_FETCH_ADDR()	do { \
	STEP_FETCH(); \
	rd = o; \
	STEP_FETCH(); \
	rs = o; \
	addr = ((uint16_t)rs << 8) | rd; \
} while(0)
#define STEP_JUMP()		do { \
	if (addr >= m->prog_size) goto addr; \
	m->cpu.pc = addr; \
} while(0)
#define STEP_CLEAR_FLAGS()	(m->cpu.status &= ~(STATUS_Z | STATUS_C))
#define STEP_CHECK_ZERO()	do { \
	if (m->cpu.reg[rd] == 0) m->cpu.status |= STATUS_Z; \
} while(0)

/* Fetches, decodes, and executes an instruction */
VM_STATE
vm_step(struct vm *m)
{
	int16_t o;
	uint8_t opcode, operands, rd, rs, imm;
	uint16_t product, addr;

	if (m->cpu.code != VM_RUNNING) {
		return m->cpu.code;
	}

	/* Fetch opcode */
	STEP_FETCH();
	opcode = (uint8_t)o;

	/* Execute Instructions */
	switch (opcode) {
	case OP_HALT:
		m->cpu.code = VM_HALTED;
		break;
	case OP_NOP:
		break;
	/* Data Movement */
	case OP_LDI:
		STEP_FETCH_IMM();
		m->cpu.reg[rd] = imm;
		break;
	case OP_MOV:
		STEP_FETCH_REGS();
		m->cpu.reg[rd] = m->cpu.reg[rs];
		break;
	/* Arithmetic */
	case OP_ADD:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		if ((uint16_t)m->cpu.reg[rd] + (uint16_t)m->cpu.reg[rs] > 255) m->cpu.status |= STATUS_C;
		m->cpu.reg[rd] += m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_SUB:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rd] < m->cpu.reg[rs]) m->cpu.status |= STATUS_C;
		m->cpu.reg[rd] -= m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_MUL:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		product = (uint16_t)m->cpu.reg[rd] * (uint16_t)m->cpu.reg[rs];
		if (product > 255) m->cpu.status |= STATUS_C;
		m->cpu.reg[rd] = (uint8_t)product;
		STEP_CHECK_ZERO();
		break;
	case OP_DIV:
		STEP_FETCH_REGS();
		if (m->cpu.reg[rs] == 0) goto divz;
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] /= m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_MOD:
		STEP_FETCH_REGS();
		if (m->cpu.reg[rs] == 0) goto divz;
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] %= m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_INC:
		STEP_FETCH_REG();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rd]++ == 255) m->cpu.status |= STATUS_C;
		STEP_CHECK_ZERO();
		break;
	case OP_DEC:
		STEP_FETCH_REG();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rd]-- == 0) m->cpu.status |= STATUS_C;
		STEP_CHECK_ZERO();
		break;
	/* Bitwise Operations */
	case OP_AND:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] &= m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_OR:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] |= m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_XOR:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] ^= m->cpu.reg[rs];
		STEP_CHECK_ZERO();
		break;
	case OP_NOT:
		STEP_FETCH_REG();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] = ~m->cpu.reg[rd];
		STEP_CHECK_ZERO();
		break;
	case OP_SHL:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rs] > 8) {
			m->cpu.reg[rd] = 0;
		} else if (m->cpu.reg[rs] != 0) {
			if ((m->cpu.reg[rd] >> (8 - m->cpu.reg[rs])) & 1) m->cpu.status |= STATUS_C;
			m->cpu.reg[rd] = (uint8_t)((uint16_t)m->cpu.reg[rd] << m->cpu.reg[rs]);
		}
		STEP_CHECK_ZERO();
		break;
	case OP_SHR:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rs] > 8) {
			m->cpu.reg[rd] = 0;
		} else if (m->cpu.reg[rs] != 0) {
			if ((m->cpu.reg[rd] >> (m->cpu.reg[rs] - 1)) & 1) m->cpu.status |= STATUS_C;
			m->cpu.reg[rd] >>= m->cpu.reg[rs];
		}
		STEP_CHECK_ZERO();
		break;
	/* Control Flow */
	case OP_CMP:
		STEP_FETCH_REGS();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rd] < m->cpu.reg[rs]) m->cpu.status |= STATUS_C;
		if (m->cpu.reg[rd] == m->cpu.reg[rs]) m->cpu.status |= STATUS_Z;
		break;
	case OP_JMP:
		STEP_FETCH_ADDR();
		STEP_JUMP();
		break;
	case OP_JE:
		STEP_FETCH_ADDR();
		if (m->cpu.status & STATUS_Z) STEP_JUMP();
		break;
	case OP_JNE:
		STEP_FETCH_ADDR();
		if (!(m->cpu.status & STATUS_Z)) STEP_JUMP();
		break;
	case OP_JLT:
		STEP_FETCH_ADDR();
		if (m->cpu.status & STATUS_C) STEP_JUMP();
		break;
	case OP_JLE:
		STEP_FETCH_ADDR();
		if ((m->cpu.status & STATUS_C) || (m->cpu.status & STATUS_Z)) STEP_JUMP();
		break;
	case OP_JGT:
		STEP_FETCH_ADDR();
		if (!(m->cpu.status & (STATUS_C | STATUS_Z))) STEP_JUMP();
		break;
	case OP_JGE:
		STEP_FETCH_ADDR();
		if (!(m->cpu.status & STATUS_C)) STEP_JUMP();
		break;
	/* Memory Access */
	case OP_LD:
		STEP_FETCH_REGS();
		m->cpu.reg[rd] = m->ram[m->cpu.reg[rs]];
		break;
	case OP_ST:
		STEP_FETCH_REGS();
		m->ram[m->cpu.reg[rd]] = m->cpu.reg[rs];
		break;
	case OP_LDA:
		STEP_FETCH_IMM();
		m->cpu.reg[rd] = m->ram[imm];
		break;
	case OP_STA:
		STEP_FETCH_IMM();
		m->ram[imm] = m->cpu.reg[rd];
		break;
	/* Immediate Operations */
	case OP_ADDI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		if ((uint16_t)m->cpu.reg[rd] + (uint16_t)imm > 255) m->cpu.status |= STATUS_C;
		m->cpu.reg[rd] += imm;
		STEP_CHECK_ZERO();
		break;
	case OP_SUBI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rd] < imm) m->cpu.status |= STATUS_C;
		m->cpu.reg[rd] -= imm;
		STEP_CHECK_ZERO();
		break;
	case OP_MULI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		product = (uint16_t)m->cpu.reg[rd] * (uint16_t)imm;
		if (product > 255) m->cpu.status |= STATUS_C;
		m->cpu.reg[rd] = (uint8_t)product;
		STEP_CHECK_ZERO();
		break;
	case OP_DIVI:
		STEP_FETCH_IMM();
		if (imm == 0) goto divz;
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] /= imm;
		STEP_CHECK_ZERO();
		break;
	case OP_MODI:
		STEP_FETCH_IMM();
		if (imm == 0) goto divz;
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] %= imm;
		STEP_CHECK_ZERO();
		break;
	case OP_ANDI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] &= imm;
		STEP_CHECK_ZERO();
		break;
	case OP_ORI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] |= imm;
		STEP_CHECK_ZERO();
		break;
	case OP_XORI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		m->cpu.reg[rd] ^= imm;
		STEP_CHECK_ZERO();
		break;
	case OP_SHLI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		if (imm > 8) {
			m->cpu.reg[rd] = 0;
		} else if (imm != 0) {
			if ((m->cpu.reg[rd] >> (8 - imm)) & 1) m->cpu.status |= STATUS_C;
			m->cpu.reg[rd] = (uint8_t)((uint16_t)m->cpu.reg[rd] << imm);
		}
		STEP_CHECK_ZERO();
		break;
	case OP_SHRI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		if (imm > 8) {
			m->cpu.reg[rd] = 0;
		} else if (imm != 0) {
			if ((m->cpu.reg[rd] >> (imm - 1)) & 1) m->cpu.status |= STATUS_C;
			m->cpu.reg[rd] >>= imm;
		}
		STEP_CHECK_ZERO();
		break;
	case OP_CMPI:
		STEP_FETCH_IMM();
		STEP_CLEAR_FLAGS();
		if (m->cpu.reg[rd] < imm) m->cpu.status |= STATUS_C;
		if (m->cpu.reg[rd] == imm) m->cpu.status |= STATUS_Z;
		break;
	default:
		m->cpu.code = VM_ERR_OPCD;
	}
	return m->cpu.code;
eof:
	m->cpu.code = VM_ERR_EOF;
	return m->cpu.code;
oprd:
	m->cpu.code = VM_ERR_OPRD;
	return m->cpu.code;
divz:
	m->cpu.code = VM_ERR_DIVZ;
	return m->cpu.code;
addr:
	m->cpu.code = VM_ERR_ADDR;
	return m->cpu.code;
}

/* Repeatedly runs vm_step until execution stops */
VM_STATE 
vm_run(struct vm *m)
{
	while (m->cpu.code == VM_RUNNING) {
		vm_step(m);
	}
	return m->cpu.code;
} 

int
main(int argc,
	char **argv)
{
	FILE *file;
	uint8_t *prog;
	long size;
	struct vm m;

	/* Open Bytecode File */
	if (!(file = fopen("out.bin", "rb"))) {
		fprintf(stderr, "Error: Could not open out.bin\n");
		return -1;
	}

	/* Determine Program Size */
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	rewind(file);
	if (size <= 0 || size > UINT16_MAX) {
		fprintf(stderr, "Error: Invalid program size\n");
		fclose(file);
		return -1;
	}

	/* Allocate and Read Program Memory */
	if (!(prog = (uint8_t *)malloc(size))) {
		fclose(file);
		return -1;
	}
	if (fread(prog, 1, size, file) != (size_t)size) {
		fprintf(stderr, "Error: Could not read program\n");
		fclose(file);
		free(prog);
		return -1;
	}
	fclose(file);

	/* Execute Program */
	vm_load(&m, prog, (uint16_t)size);
	vm_run(&m);

	free(prog);
	return m.cpu.code == VM_HALTED ? 0 : -1;
}