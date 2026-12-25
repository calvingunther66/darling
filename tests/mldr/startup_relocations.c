// mldr is started for every exec in the guest, and ld.so applies its dynamic relocations each time, before main: each
// one is work, and each page with one becomes a private copy. Large tables must therefore hold offsets or the data
// itself instead of pointers (see emu_hl_str_t in src/startup/mldr/emu/emu_hostlib.h).
//
//   startup_relocations <mldr>
//
// fails if the ELF file has more relocations than MAX_RELOCATIONS.

#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The handwritten tables, vtables and imports need about 2000; the tables of names had over 30000.
#define MAX_RELOCATIONS 5000

// The number of relocations in a DT_RELR table: an address is one relocation, and a bitmap (lowest bit set) one for
// each of its other set bits.
static size_t count_relr(const Elf64_Relr* relr, size_t n)
{
	size_t count = 0;
	for (size_t i = 0; i < n; i++)
		count += (relr[i] & 1) ? (size_t)__builtin_popcountll(relr[i]) - 1 : 1;
	return count;
}

int main(int argc, char** argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: %s <ELF file>\n", argv[0]);
		return 2;
	}
	FILE* f = fopen(argv[1], "rb");
	if (f == NULL) {
		perror(argv[1]);
		return 2;
	}
	fseek(f, 0, SEEK_END);
	const long size = ftell(f);
	rewind(f);
	unsigned char* data = size > (long)sizeof(Elf64_Ehdr) ? malloc((size_t)size) : NULL;
	if (data == NULL || fread(data, 1, (size_t)size, f) != (size_t)size) {
		fprintf(stderr, "%s: cannot read it\n", argv[1]);
		return 2;
	}
	fclose(f);

	const Elf64_Ehdr* eh = (const Elf64_Ehdr*)data;
	if (memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0 || eh->e_ident[EI_CLASS] != ELFCLASS64 || eh->e_shnum == 0 ||
	    eh->e_shoff + (size_t)eh->e_shnum * sizeof(Elf64_Shdr) > (size_t)size) {
		fprintf(stderr, "%s: not a 64-bit ELF file with section headers\n", argv[1]);
		return 2;
	}
	const Elf64_Shdr* sh = (const Elf64_Shdr*)(data + eh->e_shoff);
	size_t count = 0;
	for (int i = 0; i < eh->e_shnum; i++) {
		if (!(sh[i].sh_flags & SHF_ALLOC))
			continue; // --emit-relocs: not for ld.so
		if (sh[i].sh_type == SHT_RELA)
			count += sh[i].sh_size / sizeof(Elf64_Rela);
		else if (sh[i].sh_type == SHT_RELR && sh[i].sh_offset + sh[i].sh_size <= (size_t)size)
			count += count_relr((const Elf64_Relr*)(data + sh[i].sh_offset), sh[i].sh_size / sizeof(Elf64_Relr));
	}
	free(data);
	printf("%zu dynamic relocations (at most %d)\n", count, MAX_RELOCATIONS);
	return count > MAX_RELOCATIONS;
}
