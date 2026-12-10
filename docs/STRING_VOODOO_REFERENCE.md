# Referência histórica — Voodoo

O autor escolheu a API BASIC. Este inventário é histórico e não descreve métodos disponíveis ou uma implementação pendente aprovada.

# Entrega 5 — inventário e contrato da API String

Estado: funções globais BASIC implementadas na entrega 5A; a classe Voodoo permanece adiada por decisão posterior do autor. O inventário abaixo é da referência e não significa que os métodos estejam implementados no ScriptPIE.

Implementado: Left, Right, Mid, Chr, Asc, Len, LenB, Trim, LTrim, RTrim, LCase, UCase, InStr, InStrRev, StrComp, Replace, Space, String e StrReverse. O contrato atual, códigos, opcionais, constantes vb... e adaptação a String Code estão no README.

## Diretriz do autor

Manter duas APIs separadas:

1. Funções globais de legado BASIC, como Left, Right, Mid, Chr, Asc e Trim, seguindo o comportamento VB6.
2. Métodos e propriedades de String seguindo o padrão da classe Voodoo.

Fonte conferida: C:\_Arduino\Regex\Voodoo.h, fastCoreOut.h, fullCoreOut.h, auxCoreOut.h, auxiliares privados e exemplos em Regex.ino. cString.h e Regex.h são referências distintas e não foram somados à API Voodoo.

## API pública Voodoo — nomes originais, sobrecargas agrupadas

### Construção e associação do buffer

- Voodoo(): objeto vazio.
- Voodoo(buffer, capacity, currentLen=0): associa armazenamento externo.
- setBuffer(buffer, size): associa outro buffer e mede o conteúdo.
- c_str(): acesso ao texto terminado em zero.

### Estado e consultas

- length(): quantidade de bytes de conteúdo, sem o terminador.
- capacity(): tamanho do buffer, incluindo espaço para terminador.
- remaining(): capacity - length; inclui o espaço do terminador.
- isEmpty(): conteúdo de comprimento zero.
- isBlank(): vazio ou apenas espaço/Tab/LF/CR.
- isAscii(): conteúdo não vazio formado por ASCII textual válido (Tab/LF/CR e 32–126).

### Atribuição, concatenação e formatação

- set(char ou string): substitui o conteúdo; retorna Boolean.
- clear(fullWipe=false): esvazia; fullWipe limpa o buffer inteiro.
- concat(char, string, inteiros com base=10, real com decimals=2): acrescenta; retorna Boolean.
- setf(format, ...): formatação printf substituindo o texto.
- appendf(format, ...): formatação printf acrescentando texto.

### Comparação e buscas literais

- equals(text), compareTo(text), equalsIgnoreCase(text).
- startsWith(prefix), endsWith(suffix).
- startsWithIgnoreCase(prefix), endsWithIgnoreCase(suffix).
- contains(text, from=0), indexOf(char/text, from=0).
- containsIgnoreCase(text), indexOfIgnoreCase(text, from=0).
- lastIndexOf(char/text [, fromIndex]).
- count(char/text, allowOverlap=false para texto).

IndexOf/LastIndexOf retornam -1 na ausência de correspondência. A maioria das variantes de case-insensitive é explicitamente ASCII; equalsIgnoreCase usa strcasecmp na referência.

### Caracteres e cópia de trechos

- charAt(index): lê um byte; retorna zero fora dos limites.
- setCharAt(index, char): altera um byte; fora dos limites não altera.
- substring(target, startIndex, endIndex): copia para outra Voodoo ou buffer de destino; não altera o receptor.

### Recortes e alterações — modificam o próprio objeto

- left(count), right(count).
- mid(start, count), slice(start, count).
- crop(beginIndex, endIndex).
- remove(index), remove(index, count).
- insert(index, char/text).
- replace(char, char), replace(targetText, replacementText).
- replace(index, lenToRemove, replacementText).

Essas operações de edição retornam Boolean na referência, não uma nova String. Em replace(char,char), o Boolean informa se houve alteração; as outras sobrecargas têm contratos próprios de sucesso.

### Limpeza e caixa — modificam o próprio objeto

- ltrim(), rtrim(), trim(): removem espaço, Tab, LF e CR nas extremidades.
- toLowerCase(), toUpperCase(), swapCase(): transformação ASCII.
- reverse(): inverte bytes.
- sanitizer(all=false): substitui bytes fora do ASCII textual por espaço e trata zeros; all abrange o buffer reservado.

### Preenchimento — modifica o próprio objeto

- zfill(width).
- padLeft(width, padChar=' '), padRight(width, padChar=' ').
- center(width, padChar=' ').
- repeat(char, count): substitui o conteúdo por repetições.

### Conversão e extração numérica

- toInt(), toFloat(), toDouble().
- parseIntAfter(prefixPattern, defaultValue=0).
- parseFloatAfter(prefixPattern, defaultValue=0.0).

As conversões da referência usam atol/atof; os métodos After localizam o prefixo pelo motor Search e aceitam o valor padrão quando a extração não começa validamente. Não há TryParse na API atual da Voodoo.

### Split

- split(delimiters, callback): chama callback(token, index, length) para cada trecho, incluindo vazios.
- split(index, delimiters, destination, destinationSize): copia um token escolhido.

Delimiters é um conjunto de caracteres separadores, não uma substring separadora única. A projeção para a linguagem de script precisa adaptar callbacks e destinos.

### Padrões — motor completo

- matches(pattern, ignoreCase=false): Boolean, casamento do texto completo.
- find(pattern, ignoreCase=false): índice do primeiro casamento ou -1.
- search(pattern, ignoreCase=false): retorna VoodooMatch.

VoodooMatch contém index, length e success; ausência retorna {-1, 0, false}. O dialeto é próprio/híbrido e deve seguir os testes da Voodoo, sem assumir equivalência a regex padrão.

### Padrões — motor rápido

- tokenDefault(), tokenClear().
- tokenChar(text), tokenRange(firstChar, lastChar).
- fastSearch(pattern): retorna VoodooMatch.
- fastMatches(pattern, exactMatch=true): retorna comprimento inteiro consumido, não Boolean.

O motor Fast é distinto do completo: usa #, ?, suas formas com + e um mapa de caracteres aceitos. Não substituir um pelo outro silenciosamente.

### Cópia para armazenamento externo

- copyTo(output, outputSize, index=0).
- toCharArray(output, outputSize).
- getBytes(output, outputSize, index=0).

CopyTo/ToCharArray acrescentam terminador; GetBytes copia bytes e retorna a quantidade, sem exigir terminador.

### Operadores C++ presentes na referência

- Acesso por [] de leitura/escrita.
- Atribuição e +=, com sobrecargas de caracteres, texto e números.
- Comparações ==, !=, <, >, <=, >= com texto.
- Conversão explícita para bool e conversão para const char*.

Esses operadores da referência não são automaticamente novos operadores aprovados para o ScriptPIE. A linguagem conserva as regras da entrega 4: + não concatena strings, & exige duas strings e Boolean não se mistura implicitamente com números.

Sobrecargas PROGMEM/F(), ponteiros, buffers externos, varargs printf e representação nativa exigem adaptação; não são dependências Arduino da IDE. ReadUntil existe em cString.h, mas não nesta classe Voodoo.

## Contrato posicional e mutabilidade da referência

- Índices começam em zero e representam bytes.
- Crop/Substring recebem início inclusivo e fim exclusivo.
- Mid/Slice recebem início e quantidade.
- Left/Right/Mid/Slice/Crop/Remove/Insert/Replace e transformações alteram o receptor.
- Substring copia para destino; consultas não modificam o receptor.

Exemplo conceitual para separar as APIs:

```vb
Dim texto As String = "ABCDE"
Dim parte As String = Left(texto, 2)  // BASIC: retorna AB; texto permanece ABCDE.
texto.Left(2)                         // Voodoo: altera texto para AB.
```

## Funções BASIC/VB6 — separadas da classe

Implementados como funções globais: Left, Right, Mid, Chr, Asc, Trim/LTrim/RTrim, Len/LenB, LCase/UCase, InStr/InStrRev, StrComp, Replace, Space, String e StrReverse. Split/Join e outras variantes W/B continuam evoluções separadas, vinculadas a arrays/codificação, sem assumir silenciosamente o layout BSTR do Windows. O contrato atual completo está no README.

Funções retornam valores; não alteram o argumento String (Mid como instrução de atribuição é um recurso separado). Posições de Mid/InStr seguem base 1; índices de métodos Voodoo seguem base 0. A compatibilidade de texto precisa ser definida em conjunto com Option String Code.

## Decisão futura para a API Voodoo

Hoje String.Length conta caracteres/code points no modo UTF-8 e String.ByteLength conta bytes. Na Voodoo original, Length e todas as posições contam bytes. Em ASCII/CP1252 essa diferença não existe; em UTF-8, "ação" tem 4 code points e 6 bytes.

É preciso escolher explicitamente entre preservar o contrato textual atual com métodos de índice por caractere, seguir a referência por bytes (redefinindo Length/introduzindo CharLength), ou expor unidades diferentes de forma explícita. Não mudar Length nem produzir UTF-8 inválido silenciosamente.
