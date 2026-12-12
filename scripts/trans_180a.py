import re

def translate_func():
    with open('disassembly/annotated/CODE_8.asm') as f:
        lines = f.readlines()
    
    start = -1
    end = -1
    for i, line in enumerate(lines):
        if 'func_seg8_0x180A:' in line:
            start = i
        if start != -1 and line.strip() == 'rts' and i > start:
            end = i
            break
            
    func_lines = lines[start:end+1]
    for line in func_lines:
        print(line.strip('\n'))

translate_func()
