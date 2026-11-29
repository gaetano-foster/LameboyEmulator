#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <vector>
#include "isa.h"

/* Instruction Operand Formats */
enum operand_format {
	F_NONE,		// Opcode only
	F_REG,		// Opcode + register
	F_REGS,		// Opcode + two packed registers
	F_IMM,		// Opcode + register + 8-bit immediate
	F_ADDR		// Opcode + 16-bit address (little-endian)
};

/*
Instruction Metadata

name: assembly mnemonic
opcode: corresponding ISA opcode
format: determines operand parsing and bytecode encoding
*/
struct instruction {
	const char *name;
	uint8_t opcode;
	enum operand_format format;
};

/*
Program Label

name: label identifier, including the @ prefix
addr: absolute byte offset within the assembled program
*/
struct label {
	char name[80];
	uint16_t addr;
};

/* Named constant or register alias, stored as an operand token */
struct equate {
	char name[80];
	char value[80];
};

/* Instruction Lookup Table */
static const struct instruction instructions[] = {
	/* CPU Control */
	{"HALT", OP_HALT, F_NONE},
	{"NOP",  OP_NOP,  F_NONE},
	/* Data Movement */
	{"LDI",  OP_LDI,  F_IMM},
	{"MOV",  OP_MOV,  F_REGS},
	/* Arithmetic Operations */
	{"ADD",  OP_ADD,  F_REGS},
	{"SUB",  OP_SUB,  F_REGS},
	{"MUL",  OP_MUL,  F_REGS},
	{"DIV",  OP_DIV,  F_REGS},
	{"MOD",  OP_MOD,  F_REGS},
	{"INC",  OP_INC,  F_REG},
	{"DEC",  OP_DEC,  F_REG},
	/* Bitwise Operations */
	{"AND",  OP_AND,  F_REGS},
	{"OR",   OP_OR,   F_REGS},
	{"XOR",  OP_XOR,  F_REGS},
	{"NOT",  OP_NOT,  F_REG},
	{"SHL",  OP_SHL,  F_REGS},
	{"SHR",  OP_SHR,  F_REGS},
	/* Control Flow */
	{"CMP",  OP_CMP,  F_REGS},
	{"JMP",  OP_JMP,  F_ADDR},
	{"JE",   OP_JE,   F_ADDR},
	{"JNE",  OP_JNE,  F_ADDR},
	{"JLT",  OP_JLT,  F_ADDR},
	{"JLE",  OP_JLE,  F_ADDR},
	{"JGT",  OP_JGT,  F_ADDR},
	{"JGE",  OP_JGE,  F_ADDR},
	/* Memory Access */
	{"LD",   OP_LD,   F_REGS},
	{"ST",   OP_ST,   F_REGS},
	{"LDA",  OP_LDA,  F_IMM},
	{"STA",  OP_STA,  F_IMM},
	/* Immediate Operations */
	{"ADDI", OP_ADDI, F_IMM},
	{"SUBI", OP_SUBI, F_IMM},
	{"MULI", OP_MULI, F_IMM},
	{"DIVI", OP_DIVI, F_IMM},
	{"MODI", OP_MODI, F_IMM},
	{"ANDI", OP_ANDI, F_IMM},
	{"ORI",  OP_ORI,  F_IMM},
	{"XORI", OP_XORI, F_IMM},
	{"SHLI", OP_SHLI, F_IMM},
	{"SHRI", OP_SHRI, F_IMM},
	{"CMPI", OP_CMPI, F_IMM},
	/* Output Instructions */
	{"ON",	 OP_ON,	  F_REGS},
	{"OFF",	 OP_OFF,  F_REGS},
	{"CLR",  OP_CLR,  F_NONE},
	/* Input Instructions */
	{"IN",	 OP_IN,	  F_REG},
	{"YIELD",OP_YIELD,F_NONE},
	{"PR",	 OP_PR,	  F_REGS},
	/* Random */
	{"RNG",	 OP_RNG,  F_REG},
	/* Subroutines */
	{"CALL", OP_CALL, F_ADDR},
	{"RET",	 OP_RET,  F_NONE}

};

/* Find instruction metadata by mnemonic */
static const struct instruction *
find_instruction(const char *name)
{
	for (const auto &ins : instructions) {
		if (!strcmp(ins.name, name)) return &ins;
	}
	return NULL;
}

/* Find a previously declared label by name */
static const struct label *
find_label(const std::vector<struct label> &labels,
	const char *name)
{
	for (const auto &lbl : labels) {
		if (!strcmp(lbl.name, name)) return &lbl;
	}
	return NULL;
}

/* Find an EQU value by name, or return NULL if not defined */
static const char *
find_equate(const std::vector<struct equate> &equates,
	const char *name)
{
	if (!name) return NULL;
	for (const auto &eq : equates) {
		if (!strcmp(eq.name, name)) return eq.value;
	}
	return NULL;
}

/* Determine encoded instruction length in bytes */
static uint8_t
instruction_size(enum operand_format format)
{
	switch (format) {
	case F_NONE:
		return 1;
	case F_REG:
	case F_REGS:
		return 2;
	case F_IMM:
	case F_ADDR:
		return 3;
	}
	return 0;
}

/* Identifiers begin with a letter or underscore, followed by letters, digits or underscores */
static bool
valid_identifier(const char *name)
{
	if (!name || (!isalpha((unsigned char)*name) && *name != '_')) return false;
	for (name++; *name; name++) {
		if (!isalnum((unsigned char)*name) && *name != '_') return false;
	}
	return true;
}

/* Labels use the same identifier rules with an @ prefix */
static bool
valid_label(const char *name)
{
	return name && name[0] == '@' && valid_identifier(name + 1);
}

/*
Parse an unsigned decimal or hexadecimal integer

Returns false if the token contains invalid characters,
overflows, or exceeds the specified maximum value.
*/
static bool
parse_number(const char *token,
	unsigned long max,
	unsigned long *value)
{
	char *end;
	int base;
	if (!token || !isdigit((unsigned char)token[0])) return false;
	/* Hexadecimal literals require the 0x prefix */
	base = token[0] == '0' && (token[1] == 'x' || token[1] == 'X') ? 16 : 10;
	errno = 0;
	*value = strtoul(token, &end, base);
	return !errno && !*end && *value <= max;
}

/* Parse a register identifier (R0-R15) into its numeric index */
static bool
parse_register(const char *token,
	uint8_t *reg)
{
	unsigned long value;
	if (!token || token[0] != 'R' || !token[1]) return false;
	for (const char *p = token + 1; *p; p++) {
		if (!isdigit((unsigned char)*p)) return false;
	}
	if (!parse_number(token + 1, 15, &value)) return false;
	*reg = (uint8_t)value;
	return true;
}

/*
Read one source line and strip comments

Returns:
>  1: successfully read line
>  0: end of file
> -1: read error or line exceeds buffer capacity
*/
static int
read_line(FILE *src,
	char *buffer,
	size_t size)
{
	char *comment;
	int c;
	if (!fgets(buffer, (int)size, src)) return ferror(src) ? -1 : 0;
	/* Reject truncated lines rather than parsing partial instructions */
	if (!strchr(buffer, '\n') && !feof(src)) {
		c = fgetc(src);
		if (c != '\n' && c != EOF) return -1;
		if (ferror(src)) return -1;
	}
	/* Everything following a semicolon is ignored */
	if ((comment = strchr(buffer, ';'))) *comment = '\0';
	return 1;
}

/* Report an assembly error with its source line and offending token */
static int
assembly_error(unsigned int line,
	const char *message,
	const char *token)
{
	fprintf(stderr, "(HAMAD) Error at line %u: %s", line, message);
	if (token) fprintf(stderr, " (%s)", token);
	fputc('\n', stderr);
	return -1;
}

/*
Assemble source file into executable bytecode

First pass: calculate instruction offsets and collect labels and EQU declarations.
Second pass: substitute EQU values, resolve operands and encode instructions.

Returns 0 on success or -1 on failure.
*/
static int
assemble(FILE *src,
	std::vector<uint8_t> &bytecode)
{
	std::vector<struct label> labels;
	std::vector<struct equate> equates;
	char buffer[80];
	const char *space = " \t\r\n";
	const char *delim = " ,\t\r\n";
	uint32_t offset = 0;
	unsigned int line = 0;
	int result;

	/* First Pass: Calculate Program Size, Label Addresses and EQU Values */
	while ((result = read_line(src, buffer, sizeof(buffer))) > 0) {
		char *token = strtok(buffer, space);
		const struct instruction *ins;
		line++;
		if (!token) continue;
		/* Label declarations occupy no bytes in program memory */
		if (token[0] == '@') {
			struct label lbl = {};
			if (!valid_label(token) || strtok(NULL, space))
				return assembly_error(line, "Invalid label declaration", token);
			if (find_label(labels, token))
				return assembly_error(line, "Duplicate label", token);
			strcpy(lbl.name, token);
			lbl.addr = (uint16_t)offset;
			labels.push_back(lbl);
			continue;
		}
		/* EQU declarations occupy no bytes in program memory */
		if (!strcmp(token, "EQU")) {
			struct equate eq = {};
			const char *name = strtok(NULL, delim);
			const char *val = strtok(NULL, delim);
			unsigned long number;
			uint8_t reg;
			if (!name || !val || strtok(NULL, delim))
				return assembly_error(line, "Expected EQU name, value", token);
			if (!valid_identifier(name) || parse_register(name, &reg) || !strcmp(name, "EQU"))
				return assembly_error(line, "Invalid EQU name", name);
			if (find_equate(equates, name))
				return assembly_error(line, "Duplicate EQU name", name);
			/* Accept a numeric literal or register; operand width is checked in pass two */
			if (!parse_number(val, UINT16_MAX, &number) && !parse_register(val, &reg))
				return assembly_error(line, "Invalid EQU value", val);
			strcpy(eq.name, name);
			strcpy(eq.value, val);
			equates.push_back(eq);
			continue;
		}
		/* Advance the byte offset by the encoded instruction length */
		if (!(ins = find_instruction(token)))
			return assembly_error(line, "Unknown instruction", token);
		offset += instruction_size(ins->format);
		if (offset > UINT16_MAX)
			return assembly_error(line, "Program exceeds 65535 bytes", NULL);
	}
	if (result < 0)
		return assembly_error(line + 1, "Read error or line too long", NULL);
	if (!offset)
		return assembly_error(line, "Empty program", NULL);

	/* Rewind source and reserve space for the complete program */
	if (fseek(src, 0, SEEK_SET))
		return assembly_error(line, "Could not rewind source file", NULL);
	bytecode.reserve(offset);
	line = 0;

	/* Second Pass: Parse Operands and Generate Bytecode */
	while ((result = read_line(src, buffer, sizeof(buffer))) > 0) {
		char *token = strtok(buffer, space);
		const char *a, *b, *extra, *replacement;
		const struct instruction *ins;
		const struct label *lbl;
		uint8_t rd, rs;
		unsigned long value;
		line++;
		/* Labels and EQU declarations have already been processed */
		if (!token || token[0] == '@' || !strcmp(token, "EQU")) continue;
		if (!(ins = find_instruction(token)))
			return assembly_error(line, "Unknown instruction", token);
		/* No instruction accepts more than two operands */
		a = strtok(NULL, delim);
		b = a ? strtok(NULL, delim) : NULL;
		extra = b ? strtok(NULL, delim) : NULL;
		if (extra)
			return assembly_error(line, "Too many operands", token);
		/* Substitute named operands before validating their types and widths */
		if ((replacement = find_equate(equates, a))) a = replacement;
		if ((replacement = find_equate(equates, b))) b = replacement;
		/* Encode opcode followed by operands */
		bytecode.push_back(ins->opcode);
		switch (ins->format) {
		case F_NONE:
			if (a)
				return assembly_error(line, "Expected no operands", token);
			break;
		case F_REG:
			if (!parse_register(a, &rd) || b)
				return assembly_error(line, "Expected one register", token);
			/* Upper nibble remains zero */
			bytecode.push_back(rd);
			break;
		case F_REGS:
			if (!parse_register(a, &rd) || !parse_register(b, &rs))
				return assembly_error(line, "Expected two registers", token);
			/* Pack destination into upper nibble, source into lower */
			bytecode.push_back((uint8_t)((rd << 4) | rs));
			break;
		case F_IMM:
			if (!parse_register(a, &rd) || !parse_number(b, UINT8_MAX, &value))
				return assembly_error(line, "Expected register and 8-bit immediate", token);
			bytecode.push_back(rd);
			bytecode.push_back((uint8_t)value);
			break;
		case F_ADDR:
			if (!a || b)
				return assembly_error(line, "Expected one jump address", token);
			/* Resolve symbolic addresses or parse numeric addresses */
			if (a[0] == '@') {
				if (!(lbl = find_label(labels, a)))
					return assembly_error(line, "Undefined label", a);
				value = lbl->addr;
			} else if (!parse_number(a, UINT16_MAX, &value)) {
				return assembly_error(line, "Invalid jump address", a);
			}
			if (value >= offset)
				return assembly_error(line, "Jump outside program", a);
			/* Encode 16-bit address in little-endian order */
			bytecode.push_back((uint8_t)value);
			bytecode.push_back((uint8_t)(value >> 8));
			break;
		}
	}
	/* Verify that both passes produced the same program size */
	if (result < 0)
		return assembly_error(line + 1, "Read error or line too long", NULL);
	if (bytecode.size() != offset)
		return assembly_error(line, "Program size mismatch", NULL);
	return 0;
}

int
main(int argc,
	char **argv)
{
	FILE *src, *out;
	std::vector<uint8_t> bytecode;
	const char *path;
	bool write_error;

	/* Validate Command Line Arguments */
	if (argc < 2 || argc > 3) {
		fprintf(stderr, "Usage: %s source.asm [output.rom]\n", argv[0]);
		return -1;
	}
	path = argc == 3 ? argv[2] : "game.rom";
	if (!strcmp(argv[1], path)) {
		fprintf(stderr, "(HAMAD) Error: Source and output paths must differ\n");
		return -1;
	}

	/* Open and Assemble Source File */
	if (!(src = fopen(argv[1], "r"))) {
		fprintf(stderr, "(HAMAD) Error: Invalid file at %s\n", argv[1]);
		return -1;
	}
	int result = assemble(src, bytecode);
	fclose(src);
	if (result) return result;

	/* Write Assembled Bytecode to Binary File */
	if (!(out = fopen(path, "wb"))) {
		fprintf(stderr, "(HAMAD) Error: Could not open %s\n", path);
		return -1;
	}
	write_error = fwrite(bytecode.data(), 1, bytecode.size(), out) != bytecode.size();
	if (fclose(out) || write_error) {
		fprintf(stderr, "(HAMAD) Error: Could not write %s\n", path);
		return -1;
	}
	printf("(HAMAD) Wrote %u bytes to %s\n", (unsigned)bytecode.size(), path);
	return 0;
}