#ifndef __ISA_H__
#define __ISA_H__

/* CPU control */
enum opcode {
	OP_HALT		= 0x00,
	OP_NOP		= 0x01,
	/* Data Movement */
	OP_LDI		= 0x02,
	OP_MOV		= 0x03,
	/* Arithmetic Operations */
	OP_ADD		= 0x04,
	OP_SUB		= 0x05,
	OP_MUL		= 0x06,
	OP_DIV		= 0x07,
	OP_MOD		= 0x08,
	OP_INC		= 0x09,
	OP_DEC		= 0x0A,
	/* Bitwise Operations */
	OP_AND		= 0x0B,
	OP_OR		= 0x0C,
	OP_XOR		= 0x0D,
	OP_NOT		= 0x0E,
	OP_SHL		= 0x0F,
	OP_SHR		= 0x10,
	/* Control Flow */
	OP_CMP		= 0x11,
	OP_JMP		= 0x12,
	OP_JE		= 0x13,
	OP_JNE		= 0x14,
	OP_JLT		= 0x15,
	OP_JLE		= 0x16,
	OP_JGT		= 0x17,
	OP_JGE		= 0x18,
	/* Memory Access */
	OP_LD		= 0x19,
	OP_ST		= 0x1A,
	OP_LDA		= 0x1B,
	OP_STA		= 0x1C,
	/* Immediate Operations */
	OP_ADDI		= 0x20,
	OP_SUBI		= 0x21,
	OP_MULI		= 0x22,
	OP_DIVI		= 0x23,
	OP_MODI		= 0x24,
	OP_ANDI		= 0x25,
	OP_ORI		= 0x26,
	OP_XORI		= 0x27,
	OP_SHLI		= 0x28,
	OP_SHRI		= 0x29,
	OP_CMPI		= 0x2A,
	/* Output Operations */
	OP_ON		= 0x2B,
	OP_OFF		= 0x2C,
	OP_CLR		= 0x2D,
	/* Input Operations */
	OP_IN		= 0x2E,
	OP_YIELD	= 0x2F,
	OP_PR		= 0x30,
	/* Random */
	OP_RNG		= 0x31,
	/* Subroutines */
	OP_CALL		= 0x32,
	OP_RET		= 0x33,
	/* Invalid Instruction */
	OP_INVALID = 0xFF
};

#endif