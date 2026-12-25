# Builds r1sim using the Musashi 68k core from the rosco_m68k repository.
MUSASHI ?= ../../../rosco_m68k/code/tools/r68k/musashi
B = build

$(B)/r1sim: r1sim.c $(B)/m68kops.c
	$(CC) -O2 -Wall -I$(B) -o $@ r1sim.c $(B)/m68kcpu.c $(B)/m68kops.c $(B)/softfloat/softfloat.c $(B)/m68kdasm.c -lm

$(B)/m68kops.c:
	mkdir -p $(B)
	cp -r $(MUSASHI)/* $(B)/
	sed -i -E 's/(M68K_EMULATE_INT_ACK +).*/\1OPT_ON/; s/(M68K_ILLG_HAS_CALLBACK\s+).*/\1OPT_OFF/; s/(M68K_EMULATE_ADDRESS_ERROR +).*/\1OPT_ON/; s/(M68K_INSTRUCTION_HOOK +).*/\1OPT_SPECIFY_HANDLER/; s/(M68K_INSTRUCTION_CALLBACK\(pc\) +).*/\1r1sim_instr_hook(pc)/' $(B)/m68kconf.h
	sed -i 's/^#endif \/\* M68KCONF__HEADER \*\//void r1sim_instr_hook(unsigned pc);\n&/' $(B)/m68kconf.h
	$(CC) -o $(B)/m68kmake $(B)/m68kmake.c
	cd $(B) && ./m68kmake

clean:
	rm -rf $(B)
