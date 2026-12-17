
A standalone compiler toolchain to produce machine code for various targets.


This includes a programming language and an assembler.

Assembler is needed for inline assembly. But also nice to write
assembly in general, not specific to the inline assembly in the programming language.

We have a couple of options:
- Compile a file.s which is assembled into object file. There are labels, sections like GCC.
- Something else. Perhaps the programming language is assembler and programming language at the same time.

## Experiences

Write a 
Optimize a compute heavy function with assembly. This is done with a function written entirely in assembly or parts of a function written in assembly (inline assembly).

Write boot loader code in assembly. This is mostly purely assembly with controll over how big the labels, instructions, sections are and which sections each piece of instructions go.

## Syntax








