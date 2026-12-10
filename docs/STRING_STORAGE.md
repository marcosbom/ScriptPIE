# String — ANSI/Unicode, cabeçalho e acesso nativo

## Dois padrões de armazenamento

```vb
Option String Code ANSI
// ou
Option String Code Unicode
```

Unicode é o padrão quando a opção é omitida. A opção é global para as duas abas, deve preceder instruções/declarações e pode ser repetida nas duas abas se for igual. Os antigos nomes UTF8/UTF-8, CP1252 e ASCII foram substituídos e geram diagnóstico, sem escolher outra representação silenciosamente.

O código-fonte, os projetos JSON e a interface continuam em UTF-8. A opção controla somente os valores String do script. Literais de caractere numéricos entre aspas simples continuam sendo code points Unicode, independentemente do armazenamento de String.

| Padrão | Unidade armazenada | Len | LenB | Terminador |
|---|---|---|---|---|
| ANSI | 8 bits | quantidade de bytes/unidades | bytes de dados | 00 |
| Unicode | UTF-16 little-endian, 16 bits | quantidade de unidades de 16 bits | duas vezes a quantidade de unidades | 0000 |

ANSI usa a página ANSI do Windows para converter fonte/apresentação; a DELL usa 1252. O Core isolado possui fallback 1252; o backend Windows instala o codec da máquina antes da compilação. O conteúdo ANSI é armazenamento de bytes, inclusive 00..FF; uma página multibyte não transforma Len em contador de caracteres visuais.

Unicode conta unidades UTF-16, não grafemas/code points. `Len("😀")` é 2 e `LenB("😀")` é 4. Left/Right/Mid, índices e busca binária seguem essas unidades. Recortar uma unidade de um par substituto conserva exatamente aquela unidade no armazenamento. A apresentação substitui visualmente unidades isoladas, sem alterar o valor original. Conversões para serviços textuais que exigem texto Unicode válido continuam podendo gerar erro 1005.

## Layout físico

```text
ANSI:    [DWORD: bytes de dados][unidades de 8 bits ][00]
Unicode: [DWORD: bytes de dados][unidades de 16 bits][0000]
          ^ 32 bits sem sinal   ^ ponteiro passado à DLL
```

O cabeçalho fica nos quatro bytes imediatamente anteriores ao endereço dos dados e mede **bytes**, como no layout BSTR. Não inclui o próprio cabeçalho nem o terminador. Ele continua tendo 32 bits em um processo x64; ponteiros/handles continuam Long de 64 bits.

`Space(255)` prepara 255 unidades: 255 bytes ANSI ou 510 bytes Unicode, além do terminador e do cabeçalho. O limite atual é 1 MiB de dados por String, portanto até 1048576 unidades ANSI ou 524288 unidades Unicode. Arrays de String continuam sendo uma coleção de valores independentes, cada qual com seu armazenamento; não são um único buffer de caracteres.

Atribuição e chamadas BASIC preservam semântica de valor; o compartilhamento interno copy-on-write não torna duas variáveis aliases mutáveis. Uma alteração direta prepara a versão exclusiva da variável. Parâmetros ByRef da mesma variável referem-se ao mesmo armazenamento.

## NUL interno não muda o tamanho

O tamanho do cabeçalho só muda quando uma operação do script produz/atribui outra String. **Escrever um novo terminador pela DLL não encurta a String.** Não há strlen/wcslen, normalização ou remoção do restante após uma chamada ByRef.

```vb
Dim Texto As String = "AB" & vbNullChar & "CD"
Dim Unidades As Long = Len(Texto) // 5
Dim Bytes As Long = LenB(Texto)   // 10 no padrão Unicode
Dim Final As String = Mid(Texto, 4, 2) // CD
```

NULs internos contam no comprimento e são processados pelas funções BASIC. A preparação da capacidade usa o próprio tamanho armazenado, não uma capacidade oculta inferida pelo runtime. A DLL recebe o espaço preparado; quantidades/capacidades adicionais seguem a assinatura da função.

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

## Declare com String direto

- Declare Ansi (também o padrão do Declare) exige Option String Code ANSI quando houver parâmetros/retorno String.
- Declare Unicode exige Option String Code Unicode nesses casos.
- Incompatibilidade gera **erro de compilação 1005**, inclusive para declarações não usadas. Declare somente numérico/ponteiros não depende do padrão String.
- ByRef variável String passa o endereço dos dados originais, sem conversão ou buffer por parâmetro. Duas referências à mesma variável fornecem o mesmo endereço.
- ByVal, literais, constantes e expressões usam armazenamento independente, conservando a semântica de cópia existente.
- Elementos de arrays String e encaminhamento ByRef por rotinas BASIC também podem fornecer o armazenamento original.
- O ponteiro é emprestado durante a chamada síncrona. O runtime mantém o armazenamento e o terminador final; o cabeçalho e os dados após um NUL interno permanecem.
- A ABI continua char* / wchar_t*, conforme Declare; a mudança do layout não introduz BSTR* nem uma indireção adicional.

O script trata os comprimentos retornados:

```vb
// Funções e Procedimentos:
Declare Unicode Function NomeComputador Lib "kernel32.dll" Alias "GetComputerNameW" (ByRef Nome As String, ByRef Quantidade As Integer) As Integer

// Loop Principal (Unicode é o padrão):
Dim Nome As String
Dim Quantidade As Integer
Dim Sucesso As Integer
Dim Reservado As Long
Nome = Space(63)
Quantidade = 64
Sucesso = NomeComputador(Nome, Quantidade)
Reservado = Len(Nome) // Continua 63 após a escrita nativa.
If Sucesso <> 0 Then Nome = Left(Nome, Quantidade)
```

Quando a API somente devolve texto terminado em NUL, o script pode escolher explicitamente:

```vb
Posicao = InStr(Texto, vbNullChar)
If Posicao > 0 Then Texto = Left(Texto, Posicao - 1)
```

Um retorno Declare `As String` continua sendo um ponteiro C externo: o backend copia o texto até NUL para uma String pertencente ao runtime, no mesmo padrão declarado. Não presume que um ponteiro externo tenha cabeçalho legível nem assume a liberação da memória da DLL. AnsiPtrToString/UnicodePtrToString também exigem o padrão correspondente, sem conversão automática.

Tempo nativo continua fora do prazo BASIC; Stop aguarda a DLL terminar. Err.LastDllError é capturado antes de qualquer tratamento do retorno e permanece independente de serial/HID. Alterações nativas em ByRef são efeitos já realizados; uma falha posterior não restaura automaticamente o conteúdo anterior.

## API escolhida

O autor escolheu as funções globais BASIC, como `Texto = Right(Texto, 33)`. Métodos com ponto da classe Voodoo foram descartados como direção da API. Comprimentos são consultados por Len/LenB. Length/ByteLength com ponto foram removidas das Strings; metadados de arrays permanecem independentes.

Chr/Asc conservam a convenção BASIC ANSI de 0..255, usando a página ANSI do host; no armazenamento Unicode ocorre a representação correspondente em UTF-16. A unidade posicional de Len/Left/Mid é independente dessa convenção. Em ANSI, Chr e Asc também permitem todos os valores de byte, inclusive controles/NUL.

Exemplos: `Declare_DLL.spie` (Unicode), `Declare_DLL_ANSI.spie`, `String_ANSI.spie` e `String_Unicode.spie`. As sessões pessoais não são reescritas. O formato `.spie` v3 usa JSON UTF-8 nos dois modos.

## Validação da revisão

Passaram as 36 suítes de regressão, incluindo 1156 verificações de armazenamento, 207 das funções BASIC e 76 de Declare/DLL. As provas conferem o DWORD nos quatro bytes antes do ponteiro, todos os valores ANSI, unidades UTF-16, NUL interno, ponteiro original na DLL, aliases reais, isolamento ByVal/atribuição, arrays String e padrões incompatíveis em compilação.

O exemplo Win32 também foi executado em uma sessão isolada da IDE: nome DELL, sucesso 1, NomeReservado=63 e BytesReservados=518 após as escritas nativas; o próprio script usou os comprimentos retornados para recortar. F12 e fechamento foram confirmados. A regressão HID física aprovou 1363 verificações, 256 pares Feature Set/Get e 64 relatórios de eco. Evidências: `docs/bstr-storage-verification.json`, `build/bstr-core-verification.json` e `build/bstr-gui-verification.json`.

## Validação da indexação e remoção do ponto

A revisão de Texto(I) passou em 648 verificações próprias, cobrindo o laço solicitado nos dois modos, todos os valores de byte, unidades UTF-16, índices inválidos, escopos, temporários ByRef/DLL, recursão e rejeição das propriedades removidas. As 37 suítes de regressão passaram, incluindo ajuda, formatação e Watch.

String_Indice.spie foi executado na IDE real em sessão isolada: Len(X)=5, LenB(X)=10, I=3, X(1)=A, X(I)=NUL, Newsize=2 e Copia=AB. O tamanho de X foi preservado. F12 e fechamento foram confirmados. Evidências: `docs/string-index-verification.json` e `build/string-index-gui-verification.json`.
