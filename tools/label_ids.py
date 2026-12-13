"""Generate checked C++ label identities alongside atlas metadata."""
import re

def identifier(name):
    return ''.join(part[0].upper()+part[1:] for part in name.split('-'))

def declarations(names):
    names=list(names)
    lines=['enum class Id { '+', '.join(identifier(name) for name in names)+' };']
    families={}
    for name in names:
        match=re.fullmatch(r'(.*?)(\d+)',name)
        if match:families.setdefault(match[1],[]).append((int(match[2]),name))
    for prefix,items in families.items():
        items.sort()
        if len(items)<2:continue
        lines+=['inline constexpr Id '+identifier(prefix)+'Ids[] = {'+
                ', '.join('Id::'+identifier(name) for _,name in items)+'};']
    return lines
