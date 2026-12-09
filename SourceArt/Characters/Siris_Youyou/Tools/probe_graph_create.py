import unreal
for n in dir(unreal):
 if any(x in n.lower() for x in ['graphschema','graphnodecreator','kismet2','graphnode','animgraph']): print(n)
