# Enum: constantes inteiras nomeadas

```vb
Enum ModoControle
    Manual
    Automatico = 10
    Calibracao
End Enum

Dim Modo As Byte = ModoControle.Automatico
Dim Admitido As Integer = ModoControle.Calibracao
Dim Ultimo As Long = ModoControle.Calibracao
```

Um membro é uma constante `Long` de 64 bits. Usar `ModoControle.Automatico` em uma expressão equivale a usar `10`. A variável de destino continua com o tipo que foi declarado: `Byte`, `Short`, `Integer` ou `Long`, por exemplo. Quando o valor não cabe, vale o mesmo erro de overflow de uma atribuição com literal.

Um primeiro membro sem `=` vale zero; os próximos sem `=` valem o membro anterior mais um, respeitando o limite de `Long`. `=` aceita expressões constantes inteiras, incluindo literais hex/bin, referências a membros e operações de máscara. Membros diferentes podem ter o mesmo valor. Os nomes dos membros são imutáveis.

```vb
Enum Permissao
    Ler = 0x01
    Gravar = 0x02
    LerEGravar = Ler Or Gravar
End Enum
```

`Enum` é uma declaração de nível de módulo: pode aparecer no Loop Principal, no nível principal da Inicialização ou em fontes de código do projeto. Dentro de um `Module` nomeado, `Public:`/`Private:` controlam o acesso. De fora de um módulo, qualifique um enum público com `Modulo.Enum.Membro`; nas rotinas do próprio módulo, `Enum.Membro` também funciona. Em expressões que definem um membro, o próprio enum também aceita `Membro` sem qualificador.
