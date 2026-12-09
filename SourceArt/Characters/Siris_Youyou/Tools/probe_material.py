import unreal
for n in ['MaterialEditingLibrary','MaterialFactoryNew','MaterialExpressionTextureSampleParameter2D','MaterialExpressionScalarParameter','MaterialExpressionMultiply','MaterialExpressionConstant3Vector']:
 c=getattr(unreal,n,None); print('CLASS',n,c); print([x for x in dir(c) if not x.startswith('_')] if c else '')
