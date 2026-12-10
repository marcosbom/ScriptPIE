# Declare Function/Sub e DLLs — entrega 6E

Contrato atual: ANSI/Unicode devem coincidir com Option String Code. String possui cabeçalho DWORD de tamanho em bytes, dados contíguos e terminador. ByRef fornece o endereço original; NUL escrito pela DLL não altera o tamanho. Detalhes em STRING_STORAGE.md. Any continua somente ByRef, DWORD usa Integer e ponteiros usam Long. O tempo da chamada nativa não entra no orçamento cooperativo; a pausa real de 1 ms continua após todo o trabalho do ciclo.

## Sintaxe

As assinaturas abaixo são alternativas; cada projeto escolhe um padrão String compatível com suas declarações textuais.

```vb
Declare Function NomeLocal Lib "DLL.dll" Alias "NomeNaDll" (ByRef Texto As String) As String
Declare Ansi Sub Mostrar Lib "DLL.dll" Alias "MostrarA" (ByVal Texto As String)
Declare Unicode Function Ler Lib "DLL.dll" Alias "LerW" (Texto As String) As String
```

- Declare só é aceito na aba Funções e Procedimentos, no nível de módulo. Não possui corpo nem End Function/Sub.
- Ansi pode ser omitido; ByRef também, pois é padrão. Unicode qualifica todos os parâmetros String e o retorno As String daquela declaração.
- Lib é obrigatório; Alias é opcional. Sem Alias, preserva-se a grafia original do nome declarado para localizar o export. Os nomes locais continuam case-insensitive; o export é exato/case-sensitive. Alias "#123" identifica ordinal.
- A qualificação de texto não muda o nome exportado: escolha explicitamente a função A/W correta, por exemplo Alias "GetComputerNameW" com Declare Unicode.
- Public/Private são aceitos antes de Declare. O projeto atual usa um único conjunto global de rotinas entre as duas abas.
- Parâmetros Optional podem ter os padrões constantes já suportados. Array e Any não aceitam Optional. Funções exigem As Tipo; Sub não tem retorno.
- Continuação explícita com espaço + `_` no fim físico da linha é aceita, preservando linha/coluna dos tokens seguintes.

```vb
Declare Unicode Function NomeComputador Lib "kernel32.dll" _
    Alias "GetComputerNameW" (ByRef Nome As String, ByRef Capacidade As Integer) As Integer
```

## String de entrada e saída

Use somente `Option String Code ANSI` (8 bits) ou `Option String Code Unicode` (UTF-16, padrão). A qualificação do Declare deve coincidir quando a assinatura usa String; erro 1005 é emitido em compilação, sem conversão automática.

ByRef variável/elemento String fornece diretamente seu char* ou wchar_t*, depois do cabeçalho de 32 bits. Duas referências à mesma variável compartilham esse endereço. ByVal, literais, constantes e expressões têm armazenamento independente. A ABI não acrescenta BSTR* ou char**.

Prepare o espaço com Space(quantidade), passe a capacidade na unidade exigida pela DLL e trate explicitamente seu retorno. Um NUL escrito pela DLL não muda o DWORD, Len ou LenB, nem elimina os dados seguintes. A String mantém o terminador final além dos dados contados.

```vb
Nome = Space(63)
Capacidade = 64
Sucesso = NomeComputador(Nome, Capacidade)
// Len(Nome) continua 63. O usuário decide reduzir:
If Sucesso <> 0 Then Nome = Left(Nome, Capacidade)
```

O armazenamento completo, exemplos e convenções de UTF-16/ANSI estão em [STRING_STORAGE.md](STRING_STORAGE.md).

## Retorno As String

Uma Function As String recebe **um ponteiro retornado pela DLL**, copia imediatamente o texto terminado em NUL no mesmo padrão String do script. Isso acontece antes de seguir para outra instrução e antes de liberar os buffers temporários da chamada. Um retorno que aponta para dentro de um dos próprios buffers é válido enquanto o ponteiro permanecer legível durante a cópia.

Ponteiro nulo resulta em String vazia. O runtime não libera o ponteiro retornado nem assume um alocador. Quando a DLL exige uma liberação posterior, declare retorno As Long, copie com AnsiPtrToString/UnicodePtrToString e chame a liberação específica da DLL com esse endereço.

Não há interpretação automática de BSTR/comprimento prefixado: o contrato As String é C string terminada em NUL. O runtime limita a leitura e verifica as regiões acessíveis do processo. Texto sem terminador/maior que o limite gera erro; o valor String final continua limitado a 1 MiB.

```vb
Declare Function ObterPonteiro Lib "Minha.dll" () As Long
Dim Texto As String
Texto = AnsiPtrToString(ObterPonteiro())
```

AnsiPtrToString e UnicodePtrToString recebem endereço inteiro, copiam o conteúdo e nunca o liberam. Zero retorna String vazia. Ponteiro ilegível gera erro 5. O Watch não executa DLLs/conversores: observe as variáveis e Err.LastDllError publicados pelo script.

## Números, ponteiros, arrays e Type

| Tipo declarado | ABI Windows x64 |
| --- | --- |
| Byte | Inteiro de 8 bits sem sinal |
| Short | Inteiro de 16 bits com sinal |
| Integer | Inteiro de 32 bits com sinal; representa também os bits de DWORD |
| Long | Inteiro de 64 bits com sinal; representa também os bits de ponteiros/handles |
| Float / Double | float de 32 bits / double de 64 bits |
| Boolean | 1 byte 0/1; para BOOL Win32 use Integer |

Não são criados tipos grandes sem sinal. Um DWORD com bit alto pode aparecer negativo em Integer; ponteiros/valores de 64 bits podem aparecer negativos em Long, conservando o padrão de bits. As larguras da declaração precisam coincidir com a assinatura da DLL.

- ByVal passa o valor na ABI Win64, incluindo argumentos Float/Double e argumentos na pilha.
- ByRef numérico usa armazenamento da largura correta e recupera o valor no chamador. Referências numéricas repetidas conservam identidade; a regra de buffers separados foi definida especificamente para String.
- Arrays fixos de tipos numéricos e Type são passados ByRef diretamente no buffer original, sem conversão/cópia integral de ida/volta. Um elemento também pode ser passado por referência.
- Type usa exatamente o layout/Pack escolhido na entrega 6D; não há realinhamento automático da estrutura pela chamada DLL. Use Pack correspondente à ABI externa.
- ByVal de Type, retorno de Type por valor, callbacks BASIC e assinaturas variádicas não são oferecidos nesta primeira interface. Type/arrays por ByRef e handles Long cobrem os contratos de buffer/estado nativo desta entrega.

## Any

Any é permitido somente em parâmetros ByRef de Declare. ByVal Any é erro de declaração. Não cria uma variável Variant nem é um tipo geral para Dim/retorno.

O tipo real do argumento fornece o armazenamento: escalar de largura fixa, elemento, array fixo ou Type. O parâmetro nativo recebe seu endereço. Para String gerenciada, declare As String e escolha a codificação; arrays String não são buffers nativos fixos.

```vb
Declare Sub Processar Lib "Minha.dll" (ByRef Dados As Any, ByVal Quantidade As Integer)
```

Para transmitir um endereço como valor, declare ByVal ... As Long, em vez de ByVal Any.

## Err.LastDllError e falhas

Err.LastDllError é somente leitura e captura GetLastError imediatamente depois da função nativa, antes de leitura do ponteiro e conversões ANSI/Unicode. Usa a interpretação assinada dos 32 bits de DWORD. Começa em zero em cada execução, persiste entre ciclos/Err.Clear e é atualizado pela próxima chamada/erro do loader.

O estado capturado é restaurado no thread antes da próxima chamada nativa, evitando que operações internas de marshalling substituam o valor observado por uma chamada explícita a GetLastError. Nem toda função Win32 define LastError quando tem sucesso; consulte-o conforme o contrato da API.

Biblioteca/export não encontrado gera erro 5 com o código do Windows também capturado; tipo inválido gera 13, tamanho de String gera 14 e codificação gera 1005. On Error mantém a origem por aba/linha/coluna. Retorno normal 0/-1 de uma API não gera automaticamente erro BASIC: o usuário testa o resultado e consulta LastDllError.

Resolução/carregamento são preguiçosos e reutilizados durante a execução. Um Declare não usado não carrega a DLL. O loader segue a busca normal do Windows; Lib pode conter caminho explícito. Os módulos são liberados ao encerrar o Runtime.

## Tempo e parada

A fase de interoperabilidade nativa (resolução, marshalling, DLL e materialização de retorno) é descontada do prazo cooperativo de 15 ms do interpretador. O corpo da DLL não é instrumentado nem limitado por quantidade de instruções BASIC. Avaliação dos argumentos e instruções do script continuam sujeitas ao orçamento/cancelamento.

A chamada é síncrona, sem timeout imposto à DLL. Parar aguarda a função retornar e impede o próximo ciclo; não aborta o thread dentro de código estrangeiro. Após todo o trabalho de um ciclo concluído, incluindo DLL, publicação e monitor, o agendador preserva a pausa real mínima de 1 ms em todos os FPS, sem catch-up.

O backend atual é Windows x64 e usa a ABI Win64 por dyncall 1.4 compilado estaticamente. Core mantém somente o contrato injetado NativeServices, sem dependência de Windows/Qt. A arquitetura da DLL deve corresponder à do processo.

## Exemplo e verificação

examples/Declare_DLL.spie usa GetComputerNameW e GetModuleFileNameW; Declare_DLL_ANSI.spie usa as versões A, além de, GetCurrentProcessId e SetLastError/GetLastError do Windows. Prepara buffers por chamada, demonstra Unicode direto e cabeçalho preservado, Integer para DWORD, Long para handles e LastDllError negativo. Não publica saídas de teclado/mouse.

A suíte pie_declare_tests usa uma DLL própria compilada separadamente para conferir ABI mista, bits assinados, ByRef/Any, endereços originais, cabeçalho DWORD, aliases reais, cópia imediata de retornos internos, NUL, ACP/UTF-16, conversores de ponteiro, erros do loader e exclusão de tempo. O teste do Engine confirma descanso de 1 ms depois de chamadas maiores que 15 ms.

A revisão ANSI/Unicode possui provas de cabeçalho, ponteiro original, preservação do tamanho após NUL, aliases e cópias ByVal em StringCodeTests/DeclareTests. A distribuição registra a rodada completa em docs/verification.json.
