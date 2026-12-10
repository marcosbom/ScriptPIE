# String — funções globais BASIC

O autor escolheu a forma `Texto = Right(Texto, 33)`. A direção de API como classe/métodos com ponto foi descartada. O armazenamento e a interoperabilidade atuais estão em [STRING_STORAGE.md](STRING_STORAGE.md).

## Funções disponíveis

| Função | Operação |
|---|---|
| Left / Right | Trecho inicial/final; quantidade não negativa, limitada ao tamanho |
| Mid | Trecho com início base 1 e quantidade opcional |
| Len / LenB | Unidades armazenadas / bytes do cabeçalho, sem terminador |
| Trim / LTrim / RTrim | Remoção de espaços das extremidades, retornando outra String |
| LCase / UCase | Caixa, com NLS do Windows |
| StrReverse | Inversão das unidades armazenadas |
| InStr / InStrRev | Busca direta/reversa, base 1, zero quando não encontra |
| StrComp | Comparação normalizada em -1/0/1 |
| Replace | Substituição, com início/quantidade/compare opcionais |
| Val | Primeiro número em texto misto, como Double, com decimal vírgula/ponto e milhares validados |
| Chr / Asc | Caractere/código ANSI 0..255, conforme a convenção BASIC |
| Space / String | Repetição de espaço ou do primeiro caractere/código ANSI |

São 20 funções globais. Retornam valores, sem alterar a String recebida. Mid como instrução de atribuição não foi acrescentado. String + String continua inválido; concatenação usa `&` e exige Strings, com casts explícitos para outros tipos.

Posições são unidades de 8 bits em ANSI ou de 16 bits UTF-16 em Unicode. NUL interno conta no comprimento e não corta os dados. Unicode é o padrão; somente `Option String Code ANSI` e `Option String Code Unicode` são aceitos. Fonte/projeto/interface continuam UTF-8.

As regras BASIC de argumentos opcionais, buscas vazias, Replace retornando o sufixo quando início > 1 e comparações vbBinaryCompare/vbTextCompare/vbUseCompareOption permanecem. NLS retorna posições convertidas para unidades do armazenamento selecionado.

Constantes: vbCr, vbLf, vbCrLf, vbNewLine, vbTab, vbNullString, vbNullChar, vbBack, vbFormFeed e vbVerticalTab. Comprimentos são consultados por Len e LenB; String não possui propriedades com ponto.

## Leitura direta de caracteres — Texto(indice)

`Texto(I)` lê uma unidade da String e retorna uma String independente de comprimento 1: um byte ANSI ou uma unidade UTF-16 de 16 bits. Os índices começam em **1** e terminam em **Len(Texto)**. O terminador externo ao tamanho não é um elemento acessível. NUL dentro dos dados é um elemento normal e pode ser comparado com Chr(0).

```vb
Dim I As Long
Dim Newsize As Long
Newsize = Len(X)
For I = 1 To Len(X)
    If X(I) = Chr(0) Then
        Newsize = I - 1
        Exit For
    EndIf
Next I
```

A inicialização de Newsize mantém o tamanho original se não houver NUL. O laço não altera X nem seu cabeçalho; o usuário pode depois atribuir `X = Left(X, Newsize)`.

O índice deve ser inteiro; tipos incompatíveis geram erro 13. Zero, negativos, String vazia e índices acima de Len geram erro 9. O tamanho é consultado no cabeçalho e somente a unidade solicitada é copiada, sem percorrer/copiar a String inteira. Em Unicode, um par substituto ocupa dois índices, conforme o armazenamento de 16 bits.

A operação é uma leitura; seu resultado pode ser passado como String a funções, inclusive como temporário ByRef. Variáveis, parâmetros, Static e constantes String podem ser indexados. Chamadas de rotina continuam sendo chamadas, inclusive recursão em funções que retornam String. Arrays mantêm seus próprios limites; `Nomes(0)` continua selecionando um elemento de um array String.

**String não possui propriedades ou métodos com ponto:** use Len/LenB e Texto(I). O Watch aceita essas consultas sobre snapshots, sem executar código ou DLL. Exemplo: `examples/String_Indice.spie`.

## Escrita direta — Texto(indice) = valor

```vb
Dim Texto As String = "ABCD"
Dim Copia As String = Texto
Texto(2) = "x"          // Texto = "AxCD"; Copia = "ABCD"
Texto(4) = Chr(0)       // Len(Texto) continua 4; dados após NUL continuam válidos
```

A escrita substitui **exatamente uma unidade** no armazenamento: um byte ANSI ou uma unidade UTF-16. Não insere/remove dados, não redimensiona e não altera o DWORD de comprimento nem o terminador externo. Um emoji fora do BMP ocupa duas unidades: `Texto(I) = "😀"` não cabe em uma posição Unicode; cada metade pode ser lida/escrita separadamente por índice.

- Destino: variável String gravável, inclusive local, Static ou parâmetro ByRef. Const não pode ser alterada. Propriedades String de objetos continuam sendo valores: copie para uma variável, altere-a e atribua a propriedade.
- Índice: inteiro base 1 até Len(Texto). Zero, negativos, vazio e valores além do limite geram erro 9; tipo não inteiro gera erro 13.
- Valor: String de comprimento exatamente 1. Valor não String gera erro 13; vazio ou mais de uma unidade gera erro 5. Não há conversão implícita de número/literal de caractere numérico.
- Literal ou expressão constante inválida é diagnosticada na compilação. Variável, entrada ou retorno de função é validado em runtime antes da escrita. `Chr(0)` é uma unidade válida.
- A referência ao destino é resolvida, depois o índice é avaliado uma única vez e conferido, antes de avaliar o lado direito uma única vez. Se uma chamada do índice/lado direito substituir a variável String, o limite é verificado novamente sobre o armazenamento atual antes da escrita. Efeitos explícitos da chamada continuam seguindo o contrato normal de variáveis/On Error.
- Falha de validação não escreve bytes parcialmente nem muda o cabeçalho. On Error pode capturar os erros de runtime; erros de compilação não são capturáveis.
- Semântica de valor preservada por copy-on-write: alterar Texto não modifica Copia nem snapshots já armazenados em Regex/Split/Watch. Se o bloco já é exclusivo, escreve diretamente uma unidade, sem copiar todo o payload. ByRef altera a variável original; ByVal preserva a String do chamador.

O resultado da **leitura** Texto(I) continua uma String independente; passá-lo a um parâmetro ByRef não transforma essa leitura em alias de caractere. O Watch só lê índices e Len/LenB, sem executar atribuições.

Exemplo executável: `examples/String_Escrita.spie`.

## Extensões posteriores

Split agora é um objeto de processamento com instâncias, e Regex fornece o motor de padrões. Casts numéricos de String e Val estão entregues em [NUMERIC_TEXT.md](NUMERIC_TEXT.md). Join continua para discussão. O inventário da antiga referência ficou preservado em STRING_VOODOO_REFERENCE.md; ele não é uma lista de métodos a implementar no produto.

Exemplo das funções: `examples/String_BASIC.spie`. Exemplos de armazenamento: `examples/String_ANSI.spie` e `examples/String_Unicode.spie`.

## Validação de indexação

Foram aprovadas 1769 verificações de leitura/escrita, incluindo base 1, todos os bytes 00..FF, NUL, UTF-16/surrogates, cabeçalho/terminador, mutação exclusiva no mesmo endereço, COW, ByRef/ByVal/Static, ordem de avaliação e falhas sem escrita parcial. As 39 suítes passaram. Na IDE real, Texto ficou com unidades Z/x/C/NUL, Copia permaneceu ABCD, Len=4, LenB=8 e a substituição dinâmica não unitária produziu erro 5 sem alterar o conteúdo. Evidência: docs/regex-string-write-verification.json.
