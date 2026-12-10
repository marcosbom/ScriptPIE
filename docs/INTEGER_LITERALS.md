# Literais hexadecimais/binários e preenchimento da IDE

## Sintaxe

- Decimal: `1234`.
- Hexadecimal: `0x1234`.
- Binário: `0b1010`.

Prefixos e dígitos hexadecimais aceitam maiúsculas/minúsculas. A IDE usa prefixos `0x`/`0b` e letras hexadecimais A..F maiúsculas. É obrigatório haver ao menos um dígito após o prefixo. Não há separadores internos.

O sufixo `UL` declara um literal `ULong`: `18446744073709551615UL`, `0xFFFFFFFFFFFFFFFFUL` e `0b1UL` são exemplos. Sem `UL`, continuam valendo as regras de `Long` com sinal.

Exemplo direto nos filtros HID:

```vb
Dim Quantidade As Long = ListHID(0x2341, 0x8037)
```

`0x2341` e `0x8037` são os mesmos valores inteiros 9025 e 32823.

## Regra visual escolhida pelo autor

A IDE completa com zeros à esquerda até o próximo grupo admitido:

| Base | Grupos de dígitos, sem contar o prefixo |
|---|---|
| Hexadecimal | 2, 4, 8, 16 |
| Binário | 8, 16, 32, 64 |

Exemplos:

```text
0x1          -> 0x01
0x123        -> 0x0123
0x12345      -> 0x00012345
0x123456789  -> 0x0000000123456789
0b1          -> 0b00000001
0b100000001  -> 0b0000000100000001
```

**Zeros que já foram escritos não são removidos.** A escolha do grupo considera a quantidade de dígitos escrita, não a quantidade mínima necessária para representar o valor. Assim, 0x0001 permanece com quatro dígitos e 0x00001 cresce para 0x00000001; não encolhe para 0x01.

O preenchimento usa os mecanismos existentes de formatação: saída da linha por Enter/setas/clique/foco, Ctrl+T, formatação do documento, linhas completas coladas e a linha atual antes de executar. Não interfere enquanto o usuário ainda está digitando o literal. Prefixos incompletos como 0x/0b e tokens inválidos não são completados com valores inventados. Strings, caracteres e comentários permanecem opacos.

O Core aceita a forma curta durante a edição e em fontes fornecidas diretamente, como 0x1. O valor é idêntico à forma canônica que a IDE produz. Formatação é idempotente; completar zeros faz parte do mesmo Undo e mantém os ranges de snippets, nomes ligados e posição do cursor.

## Valores e tipos

Todo literal inteiro é **Long de 64 bits**, assim como os decimais. Grupos de 8/16/32/64 bits são apresentação, não inferência de Byte/Short/Integer.

```vb
Dim ByteValue As Byte = 0xFF       // 255
Dim Mask As Long = 0xFFFFFFFF      // 4294967295, nao -1
Dim Exact As Long = 0x0020000000000001 // 9007199254740993 exato
Dim AllBits As Long = 0xFFFFFFFFFFFFFFFF // -1
Dim SignBit As Long = 0x8000000000000000 // minimo de Long
```

Hexadecimal aceita até 16 dígitos; binário, até 64. O padrão completo de bits é interpretado como Long com sinal em complemento de dois. Isso permite máscaras com bit 63 ligado sem criar um tipo UInt64. Não há conversão intermediária para Double.

Aritmética, bitwise, deslocamentos, casts e atribuições seguem as regras existentes. Por exemplo, 0xFFFF vale 65535 e não cabe em Short; a atribuição gera erro 6. Not 0xFF opera em Long e vale -256; Not (Byte)0xFF opera em Byte e vale zero.

O sinal menos é um operador separado: -0x01 vale -1. Negar 0x8000000000000000 tenta negar o mínimo de Long e gera overflow normal. O literal decimal -9223372036854775808 continua aceito pelo tratamento existente.

As bases são aceitas em expressões, Const, parâmetros Optional, limites constantes de arrays, Case, argumentos e demais locais em que cabem inteiros. Zeros decimais à esquerda não ativam octal.

## Limites e diagnósticos

- Prefixo sem dígitos, dígito inválido, fração, sufixo ou separador interno: erro de análise 5, com posição do problema.
- Mais de 16 dígitos hex ou 64 binários: erro 6, mesmo que os excedentes sejam zeros. A IDE não apaga os zeros para esconder o excesso.
- Operações e conversões que excedem o destino: erro 6 habitual.
- A ajuda contextual do literal mostra a forma agrupada, tipo Long e valor decimal calculado estaticamente, sem executar script ou DLL.

Não foram adicionadas as grafias &H, &B, 1234h ou 1010b. Exemplo executável: `examples/BasesNumericas.spie`.
