# Base binária: larguras fixas, arrays contíguos e Type — entrega 6D

O autor priorizou esta base antes dos ordenadores e algoritmos de sensores, e confirmou a inclusão de Type utilizável no BASIC. A regra é layout previsível por posição/tipo, sem padding por padrão, com armazenamento adequado a DLLs e protocolos.

## Tipos e representação

| Tipo | Bytes | Representação binária |
| --- | ---: | --- |
| Byte | 1 | uint8_t, 0..255 |
| SByte | 1 | int8_t, -128..127 |
| Short | 2 | int16_t, -32768..32767 |
| UShort | 2 | uint16_t, 0..65535 |
| Integer | 4 | int32_t, -2147483648..2147483647 |
| UInteger | 4 | uint32_t, 0..4294967295 |
| Long | 8 | int64_t, -2^63..2^63-1 |
| ULong | 8 | uint64_t, 0..2^64-1 |
| Float | 4 | IEEE-754 binary32, equivalente a float |
| Double | 8 | IEEE-754 binary64, equivalente a double |
| Boolean | 1 | zero é False, qualquer outro byte é True; a atribuição normal grava 0 ou 1 |

Integer e Long **não são mais aliases**. Declaração, atribuição, Const, parâmetros, retorno, arrays e casts respeitam a faixa do tipo. Overflow é erro 6; conversões implícitas para inteiro não aceitam fração. Cast numérico explícito trunca a fração e verifica os limites, incluindo `(Short)valor`.

Literais inteiros sem sufixo e aritmética inteira comum produzem `Long`, exceto em operações inteiras com `ULong`. Use `UL` para literais decimais, hexadecimais ou binários de 64 bits sem sinal, como `0xFFFFFFFFFFFFFFFFUL`. O destino não muda a largura da expressão. `And`/`Or`/`Xor` inteiros conservam a maior largura dos operandos; `Not` e deslocamentos conservam a largura do operando. O deslocamento à direita preenche com zeros em tipos sem sinal e preserva o sinal nos tipos assinados. A quantidade válida é de zero até a largura menos um.

`Dim n As Wrap SByte` ou `Dim n As Wrap Byte` aplica aritmética modular na largura declarada, inclusive aos resultados intermediários. O sinal é definido pelo tipo base. Na aritmética `Wrap`, use operandos do mesmo tipo ou um literal inteiro que caiba naquele tipo. Casts e atribuições continuam verificando a faixa: `(Wrap Byte)(-1)` e `n = -1` para `Wrap Byte` dão overflow.

`Boolean` aceita números em atribuições e condições: zero é `False`, e valores diferentes de zero são `True`. O cast explícito de `Boolean` para número produz 0 ou 1. `And`, `Or` e `Xor` continuam bit a bit com dois inteiros ou lógicos com dois `Boolean`. `LSet`, `ReadBytes` e as leituras binárias de arquivos aceitam qualquer byte como representação booleana.

`RotL(valor, quantidade)` e `RotR(valor, quantidade)` fazem rotação circular preservando o tipo do primeiro argumento: `Byte` (8), `Short` (16), `Integer` (32) ou `Long` (64). Um literal inteiro sem cast tem largura de `Long`. A quantidade deve ser inteira e não negativa, e é reduzida módulo a largura. Por exemplo, `RotL((Byte)0x81, 1)` é `0x03`, enquanto o deslocamento `(Byte)0x81 << 1` dá `0x02`. A rotação aceita argumentos constantes em expressões constantes.

No trecho do PIC18 com `RLCF f,W` duas vezes, seguido de inversões do bit zero pelos bits 4, 5 e 3, use `RotL(Estado, 1) Xor (((Estado >> 4) Xor (Estado >> 5) Xor (Estado >> 3)) And 1)`, com `Estado As Byte`, antes de gravar o novo estado.

Um int ou long em C/C++ Windows costuma ter 32 bits mesmo em x64. Na interface externa, use int16_t/int32_t/int64_t explicitamente. O Boolean binário do ScriptPIE não é o BOOL de 32 bits do Win32 nem VARIANT_BOOL de 16 bits do VB6; para esses contratos declare o campo numérico de largura correspondente.

## Arrays contíguos

Arrays numéricos usam vetores do tipo físico correspondente: uint8_t, int16_t, int32_t, int64_t, float ou double. Boolean usa bytes, sem o empacotamento de bits de vector<bool>. Não há um Value por elemento no armazenamento numérico de execução.

O descritor mantém tipo, quantidade e limites separados dos dados. Um array Integer com três elementos ocupa exatamente 12 bytes de dados; um Short ocupa 6; um Long ocupa 24. O limite inferior, inclusive negativo, não muda a continuidade. `a.ByteLength` e `SizeOf(a)` consultam o tamanho binário dos dados; `a.Length` continua contando elementos.

ByRef vincula diretamente o armazenamento, inclusive para um elemento e para arrays fixos dentro de Type. ByVal faz a cópia independente exigida pela semântica da chamada. O tipo deve coincidir exatamente em ByRef; Integer/Long/Short não são intercambiáveis.

Snapshots usados pela IDE são cópias independentes para visualização e não são o buffer entregue a código nativo. Arrays String continuam gerenciados e não constituem buffers numéricos/ABI compactos.

## Type e campos fixos

Declare Type no nível de módulo, na aba de rotinas ou no Loop Principal:

```vb
Type Pacote
    Tag As Byte
    Contador As Integer
    Codigo As Short
End Type

Dim p As Pacote
p.Tag = 170
p.Contador = 305419896
p.Codigo = -2
```

O layout padrão é **Pack 1**:

| Campo | Offset | Bytes |
| --- | ---: | ---: |
| Tag | 0 | 1 |
| Contador | 1 | 4 |
| Codigo | 5 | 2 |
| Total | | 7 |

Não há padding interno nem final. A ordem declarada é preservada. Acesso interno a campos potencialmente desalinhados usa cópia escalar por memcpy, sem dereferenciar ponteiros desalinhados de Short/Integer/Long/Float/Double.

Type aceita todos os tipos fixos da tabela, Type aninhado e arrays unidimensionais de limites constantes inclusivos. Para texto dentro do layout, use `String * N`. Não há ponteiros, referências ou objetos C++ dentro do layout do Type.

```vb
Type Ponto
    X As Short
    Y As Short
End Type

Type Mensagem
    Posicao As Ponto
    Dados(0 To 7) As Byte
End Type

Dim mensagens(1) As Mensagem
mensagens(0).Posicao.X = -10
mensagens(0).Dados(3) = 42
```

Tipos podem ser referenciados antes de sua declaração. Campos duplicados, tipos desconhecidos, dependências circulares e definições vazias são rejeitados. Há limite de 32 níveis aninhados, 1024 campos por Type e 16 MiB por Type/buffer binário; os limites anteriores de quantidade de elementos de arrays também continuam valendo.

Atribuição entre o mesmo Type copia o valor; ByRef acessa o original e ByVal copia. Dim local, Static, parâmetros e retorno de Function aceitam Type. Uma referência a campo permanece vinculada ao campo lógico mesmo que uma rotina substitua o registro inteiro durante a chamada.

## Strings de largura fixa

`String * N` é permitido em campos de `Type`, em arrays fixos ou dinâmicos e em parâmetros/retornos de array de rotinas BASIC. `N` é um literal inteiro positivo e representa unidades ANSI ou UTF-16, conforme `Option String Code`. Os dados úteis podem ocupar até 1 MiB por elemento.

```vb
Type Perfil
    Versao As Integer
    Nome As String * 32
End Type
Dim Atual As Perfil
Dim Nomes(0 To 100) As String * 10
Atual.Nome = "Meu controle"
Nomes(0) = Atual.Nome
```

Cada valor começa zerado e ocupa `N + 1` unidades no bloco: N úteis e um terminador zero protegido. Para `String * 10`, são 11 bytes em ANSI e 22 em UTF-16LE, sem cabeçalho. O alinhamento natural é o da unidade (1 ou 2 bytes); `Pack` limita o alinhamento dentro do `Type`. Atribuição copia até a capacidade, preenche o restante com NUL e evita dividir um par substituto UTF-16 válido no ponto de truncamento.

`Len` e `LenB` contam toda a área útil, incluindo o preenchimento. `SizeOf` e o `.ByteLength` de um array incluem os terminadores. Para extrair somente o texto anterior ao primeiro NUL, use `InStr` e `Left`. Para editar uma unidade use `Atual.Nome(1)` ou `Nomes(0)(1)`; `N + 1` fica fora dos limites. `Files.ReadType` e `Files.ReadArray` rejeitam um terminador não zerado sem alterar o destino. O formato em disco não guarda o valor de N nem a codificação: use o mesmo layout para carregar.

## Alinhamento explícito para uma ABI

Quando a estrutura externa não for packed, declare o limite de alinhamento:

```vb
Type Cabecalho Pack 4
    Tag As Byte
    Contador As Integer
End Type
```

São aceitos Pack 1, 2, 4 ou 8. Cada campo alinha a min(Pack, alinhamento natural do tipo); Type aninhado usa seu alinhamento já resolvido. O tamanho final alinha ao maior alinhamento efetivo dos campos. O exemplo acima tem Contador no offset 4 e tamanho 8. O mesmo Type padrão Pack 1 teria offset 1 e tamanho 5.

Para compatibilidade, o consumidor precisa usar o mesmo layout. Exemplo C/C++ correspondente ao primeiro Pacote:

```cpp
#pragma pack(push, 1)
struct Pacote {
    uint8_t tag;
    int32_t contador;
    int16_t codigo;
};
#pragma pack(pop)
static_assert(sizeof(Pacote) == 7);
static_assert(offsetof(Pacote, contador) == 1);
```

Packing, largura e ordem de bytes são contratos distintos. Pack 1 não converte uma estrutura para big-endian.

## SizeOf e OffsetOf

- `SizeOf(Integer)` = 4, `SizeOf(Short)` = 2, `SizeOf(Long)` = 8.
- `SizeOf(Pacote)` ou `SizeOf(p)` = tamanho completo do Type, incluindo padding explicitamente solicitado.
- `SizeOf(array)` = quantidade * stride, inclusive arrays de Type.
- `OffsetOf(Pacote, "Contador")` = offset do campo; aceita caminhos aninhados como "Posicao.X". O caminho é literal String e ignora caixa.

Retornam Long. São chamadas de execução nesta entrega; a regra atual ainda não permite chamadas em Const/Optional ou limites de arrays. Os limites dos arrays continuam sendo expressões constantes de literais/Const/operadores/casts.

## WriteBytes e ReadBytes

```text
WriteBytes(origem, destinoByteArray [, bigEndian As Boolean = False])
ReadBytes(origemByteArray, destino [, bigEndian As Boolean = False])
```

Aceitam escalares numéricos/Boolean, Type e arrays fixos dos tipos binários. Retornam a quantidade de bytes processada, como Long. Buffer Byte começa em seu LBound e deve ter capacidade suficiente; falta de capacidade é erro 9. O restante de um buffer maior é preservado.

False produz/consome **little-endian**, True produz/consome **big-endian**. A conversão ocorre por campo/elemento, incluindo tipos aninhados e IEEE-754; não inverte a ordem dos campos nem as posições do padding. A memória nativa na distribuição Windows é little-endian.

```vb
Dim wire(6) As Byte
WriteBytes(p, wire)       // little-endian
WriteBytes(p, wire, True) // big-endian
ReadBytes(wire, p, True)
```

O tipo da expressão define o tamanho: WriteBytes de uma variável Integer usa quatro bytes; de um literal inteiro/expressão Long, oito. Para pedir quatro bytes de uma expressão, use `(Integer)expressao`.

ReadBytes prepara e valida o candidato antes de modificar o destino. Float/Double não finito gera erro 6. Falha de capacidade, validação, orçamento ou cancelamento deixa o destino intacto. WriteBytes também prepara a representação antes de gravar o destino. São cópias explícitas de serialização para um buffer de comunicação, não marshalling obrigatório de uma chamada nativa.

## LSet — cópia de prefixo binário

```vb
Dim Origem As Integer = 0x12345678
Dim Destino As Short
LSet Destino = Origem // Destino = 0x5678 no Windows
```

`LSet Destino = Origem` copia `Min(SizeOf(Destino), SizeOf(Origem))` bytes do início da representação nativa de um número, `Type` ou array de largura fixa. O destino deve ser gravável. Uma expressão numérica usada como origem usa a largura do seu tipo; um literal inteiro sem cast tem largura de `Long`.

- A cópia começa no primeiro byte de cada operando. Em um array, começa no primeiro elemento, independentemente de `LBound`.
- O excesso da origem é ignorado; os bytes do destino após o trecho copiado são preservados, inclusive em um elemento parcialmente atingido. A sobreposição é suportada. Arrays não são redimensionados; um bloco de tamanho zero não grava bytes.
- A operação copia representação binária (little-endian no Windows), incluindo padding de `Type`. O resultado é validado de acordo com os tipos do destino antes da gravação. Por exemplo, um `Float` não finito deixa o destino intacto.

## Ponte nativa e prova com DLL

A API C++ `Runtime::withNativeBuffer(nome, callback)` empresta o endereço **original** de um array fixo ou Type e informa quantidade, stride e nome do tipo. O callback recebe somente endereço/dimensões para encaminhar à interface C da DLL. Nenhum std::vector, Value, QString ou objeto C++ precisa atravessar essa interface. Campos array também podem ser acessados pelo nome do registro/campo.

O empréstimo é síncrono: o callback não redimensiona, libera ou retém o buffer após a chamada. Escritas nativas atuam diretamente no armazenamento e não precisam de cópia de retorno. A DLL deve obedecer às larguras, limites e representação definidos pelo contrato. O Declare de DLL no BASIC foi acrescentado na entrega 6E; veja DECLARE_API.md para as regras de String/Any/LastDllError e chamadas na ABI Win64.

`tests/BinaryProbe.cpp` é compilado separadamente em DLL, com exports C, inteiros de largura fixa e struct Pack 1. `pie_binary_tests` carrega a DLL, confere sizeof/offsets/dados, passa o endereço original de um array Integer e de um Type e confirma as alterações no armazenamento do interpretador. Também verifica bytes de referência little/big-endian, campos aninhados, arrays fixos, ByRef/ByVal e decodificação atômica.

## Migração e IDE

A antiga regra Integer=Long de 64 bits foi substituída. Scripts que precisam da antiga faixa de Integer devem declarar Long; parâmetros ByRef precisam acompanhar o tipo exato. Exemplos/testes do projeto foram migrados. A sessão e os arquivos do usuário não são reescritos automaticamente.

Verificação: 158 casos binários, 175 de Const/arrays, 258 de editor/formatação e 17 suítes completas aprovadas. Inclui DLL separada, identidade do ponteiro original, sizeof/offsets, bytes de referência, endian, nested/ByRef/ByVal, arrays de registros e decode atômico de Boolean/IEEE-754.

Editor reconhece Short/Type e as funções binárias. Watch mostra campos escalares/nested de Type, elementos de arrays de Type, metadados e bytes de protocolo. Veja `examples/TiposBinarios.spie`, sem saídas físicas.
