# Files — arquivos, pastas e unidades

Para ler e gravar chaves de um arquivo INI, use o objeto [`Profile`](PROFILE_API.md).

`Files` é um objeto integrado ao BASIC. Use os membros diretamente (`Files.Dir(...)`), sem `As New`.

## Caminhos

Todos os argumentos de caminho devem ser **absolutos**. No Windows são aceitos `C:\Projetos\arquivo.txt`, `C:/Projetos/arquivo.txt` e caminhos UNC completos, como `\\servidor\compartilhamento\arquivo.txt`. `C:arquivo.txt`, `\arquivo.txt`, nomes relativos, componentes `.`/`..` e caminhos de dispositivo não são aceitos. Curingas são aceitos somente no argumento `filtro` de `Dir`.

| Propriedade somente leitura | Valor |
|---|---|
| `Files.AppPath As String` | Pasta do `.spie` aberto ou salvo, com separador final. `""` se o projeto ainda não tiver um caminho próprio. O autosave de sessão não define o local do projeto. |
| `Files.LocalPath As String` | Pasta do executável ScriptPIE, com separador final. |

As duas propriedades são capturadas no início da execução. São caminhos para montar argumentos explicitamente; a API não os usa como diretório implícito. Use o modo Unicode padrão para preservar nomes fora do conjunto ANSI do projeto.

## Métodos

| Método | Contrato |
|---|---|
| `Files.Dir(caminho [, filtro As String = "*"]) As String()` | Lista nomes de arquivos e pastas diretamente dentro da pasta, sem recursão. Aceita `*` e `?`; `*.*` também lista todos. No Windows, o filtro ignora diferenças de caixa. Retorna nomes sem o caminho e ordenados. |
| `Files.Drives() As String()` | Lista raízes de unidades visíveis ao processo, como `C:\`. Não testa se uma unidade está pronta ou acessível. |
| `Files.FileExists(caminho) As Boolean` | `True` se for um arquivo regular. `False` se não existir ou for do tipo errado. |
| `Files.DirExists(caminho) As Boolean` | `True` se for uma pasta. `False` se não existir ou for do tipo errado. |
| `Files.Copy(origem, destino [, sobrescrever As Boolean = False]) As Boolean` | Copia um arquivo regular para o nome de destino exato. A pasta de destino deve existir; para substituir um arquivo, passe `True`. Não copia pastas. |
| `Files.Move(origem, destino [, sobrescrever As Boolean = False]) As Boolean` | Move ou renomeia um arquivo regular na mesma unidade. Para substituir um arquivo, passe `True`. |
| `Files.Size(caminho) As Long` | Tamanho do arquivo em bytes. |
| `Files.FileDateTime(caminho) As Date` | Data e hora da última modificação do arquivo em **UTC**. |
| `Files.Name(caminho) As String` | Último componente do caminho, incluindo a extensão. Não consulta o disco. |
| `Files.Extension(caminho) As String` | Última extensão, incluindo o ponto, ou `""` se não houver. Não consulta o disco. |
| `Files.Parent(caminho) As String` | Caminho da pasta pai, ou `""` para uma raiz. Não consulta o disco. |
| `Files.FreeSpace(caminho) As Long` | Bytes livres disponíveis ao processo para a unidade ou pasta indicada. |
| `Files.Delete(caminho) As Boolean` | Apaga o arquivo regular indicado. Não aceita pastas, curingas ou listas. |
| `Files.MkDir(caminho [, intermediarias As Boolean = False]) As Boolean` | Cria uma pasta; com `True`, pode criar as intermediárias. Se a pasta indicada já existir, retorna sucesso. |
| `Files.RmDir(caminho) As Boolean` | Remove uma pasta **vazia**. Não remove raízes nem o conteúdo da pasta. |

Nas operações de alteração, `True` indica sucesso. Argumento inválido gera erro BASIC `5`; conflito de tipo em argumento gera `13`; falha de acesso, destino já existente sem sobrescrita, arquivo inexistente em `Delete` ou pasta não vazia em `RmDir` geram `57`. Use `On Error` e `Err` para tratá-los. As alterações de disco concluídas não são revertidas se outra instrução falhar depois.

As listas são snapshots de `String()` com índice começando em 0. Resultado vazio tem `.Length = 0`, não executa o corpo de `For Each` e não tem `LBound`/`UBound`. `Dir` respeita o limite de elementos de array do runtime.

As operações de disco são síncronas e podem atrasar o ciclo. Para listar ou preparar pastas uma vez, prefira a aba Inicialização. O tempo de I/O não é cobrado do orçamento cooperativo do BASIC, mas um Stop pode aguardar a chamada de disco que estiver em andamento.

## Texto com codificação

- `Files.ReadText(caminho [, codificacao As String = "UTF-8"]) As String` decodifica texto para `Option String Code`. Aceita `UTF-8`, `ANSI` ou `UTF-16LE`, remove o BOM correspondente quando presente e preserva CRLF, LF e CR. Codificação inválida gera erro `1005`.
- `Files.WriteText(caminho, texto [, codificacao As String = "UTF-8" [, sobrescrever As Boolean = False]]) As Boolean` grava texto na codificação indicada, sem BOM e sem acrescentar quebra de linha. Se o arquivo já existir, passe `True` para substituir. Ambas as operações respeitam o limite de 1 MiB de dados no arquivo e o limite de `String` do projeto.

Veja [Json](JSON_API.md) para salvar configurações como texto UTF-8.

## Bytes de uma String

- `Files.ReadString(caminho) As String` carrega os bytes exatos para uma `String` no modo `Option String Code` do projeto. Não detecta codificação, não remove BOM nem altera quebras de linha. Em ANSI pode ler qualquer sequência de bytes; em Unicode o comprimento deve ser par (erro BASIC `1005` em caso contrário). Um arquivo vazio retorna `""`.
- `Files.WriteString(caminho, texto [, sobrescrever As Boolean = False]) As Boolean` grava exatamente `LenB(texto)` bytes. Não copia o cabeçalho interno, nem o terminador automático. Um `Chr(0)` incluído no texto, mesmo se for o último caractere, faz parte dos dados e é gravado. O método não adiciona BOM. Quando se autoriza sobrescrever, o conteúdo anterior é truncado; a operação não é um salvamento atômico.
- O limite é **1 MiB de dados** por String (erro BASIC `14` se excedido). No modo Unicode, as unidades gravadas são UTF-16LE. Um arquivo UTF-8 lido dessa forma mantém seus bytes, mas não é interpretado como UTF-8 pelo runtime.

```vb
Dim Texto As String
Dim Gravou As Boolean
If Files.AppPath <> "" Then
    Texto = "A" & Chr(0) & "B"
    Gravou = Files.WriteString(Files.AppPath & "teste.bin", Texto, True)
    Texto = Files.ReadString(Files.AppPath & "teste.bin")
    Debug.Print(LenB(Texto)) // 6 no modo Unicode; 3 no modo ANSI
End If
```

## Type e arrays binários

| Método | Contrato |
|---|---|
| `Files.WriteType(caminho, valor [, sobrescrever = False]) As Boolean` | Grava o layout binário exato do `Type`, inclusive padding definido por `Pack`. |
| `Files.ReadType(caminho, destino) As Boolean` | Lê para um `Type` gravável. O arquivo deve ter exatamente `SizeOf(destino)` bytes. |
| `Files.WriteArray(caminho, valores() [, sobrescrever = False]) As Boolean` | Grava os elementos de largura fixa em ordem, sem descritor, limites ou cabeçalho. |
| `Files.ReadArray(caminho, destino()) As Boolean` | Lê para um array de largura fixa. O tamanho de um array fixo deve coincidir; um dinâmico se ajusta à quantidade de elementos no arquivo. |

O formato é o layout binário nativo (little-endian no Windows). Aceita arrays de `Type`, arrays fixos dentro de `Type` e campos ou elementos `String * N`, incluindo o terminador protegido de cada campo. Arrays de `String` variável não formam um bloco de largura fixa. O arquivo tem o limite de 16 MiB e os limites de elementos do runtime continuam valendo. Veja [Strings de largura fixa](BINARY_LAYOUT.md#strings-de-largura-fixa).

Ao carregar um array dinâmico sem dimensões, o limite inferior é `0`. Se já estiver dimensionado, o limite inferior é preservado. Um arquivo de zero bytes limpa as dimensões de um array dinâmico; um array dinâmico sem dimensões grava zero bytes. Se precisar redimensionar um array em uso, a leitura falha com erro `10`.

`ReadType` e `ReadArray` verificam o tamanho e a representação dos valores antes de alterar o destino. Um tamanho incompatível ou um `Float` não finito, por exemplo, deixa o destino intacto. Um byte `Boolean` diferente de zero é lido como verdadeiro. Como o arquivo não guarda nomes de tipos nem uma versão de formato, ao carregar use o mesmo layout com que gravou. Para perfis duradouros, considere incluir um campo `Versao` no `Type`.

```vb
Type Configuracao
    Versao As Integer
    Ganho As Double
End Type

Dim Perfil As Configuracao
Dim Pontos() As Short
If Files.AppPath <> "" Then
    If Files.FileExists(Files.AppPath & "perfil.bin") Then
        Files.ReadType(Files.AppPath & "perfil.bin", Perfil)
    Else
        Perfil.Versao = 1
        Perfil.Ganho = 1.5
        Files.WriteType(Files.AppPath & "perfil.bin", Perfil)
    End If
    If Files.FileExists(Files.AppPath & "pontos.bin") Then Files.ReadArray(Files.AppPath & "pontos.bin", Pontos())
End If
```

## Stream: linhas e blocos incrementais

`Stream` é a instância integrada. Para arquivos independentes, declare `Dim Entrada As New Stream`. Os padrões são `Mode = "Read"` e `Encoding = "UTF-8"`. Configure essas opções antes de atribuir `File`:

```vb
Dim Linha As String
Stream.File = Files.AppPath & "dados.csv"
While Not Stream.Eof
    Linha = Stream.ReadLine()
    Debug.Print(Linha)
Wend
Stream.Close()
```

`File` recebe um caminho absoluto. Toda atribuição fecha o arquivo anterior e inicia a nova sessão; usar o mesmo caminho em `Read` volta ao início. `File = ""` fecha. `Mode` aceita `Read`, `Write` (cria ou trunca) e `Append` (cria ou grava no fim). `Encoding` aceita `UTF-8`, `ANSI` ou `UTF-16LE`. As opções ficam configuradas para a próxima abertura. `NewLine` define a quebra usada por `WriteLine`: começa em `vbCrLf` e aceita `vbLf` ou `vbCr`. A alteração vale imediatamente.

| Membro | Contrato |
|---|---|
| `ReadLine() As String` | Lê a próxima linha, sem o separador. Uma linha vazia retorna `""`. Consulte `Eof` antes de ler; no fim, `ReadLine` gera erro `62`. |
| `WriteLine(Texto) As Boolean` | Grava texto na codificação escolhida seguido de `NewLine`, sem adicionar BOM. |
| `ReadBytes(Buffer() As Byte [, Quantidade]) As Long` | Lê até a quantidade solicitada (padrão: capacidade). Retorna a quantidade obtida, zero no fim. Só altera os bytes lidos, a partir do primeiro índice. |
| `WriteBytes(Buffer() As Byte [, Quantidade]) As Long` | Grava a quantidade solicitada a partir do primeiro índice do array. |
| `ReadType(Destino) As Boolean` | Lê um `Type` inteiro; `False` entre registros no fim. Registro parcial gera erro `57` e preserva o destino. |
| `WriteType(Valor) As Boolean` | Grava um `Type` pelo layout binário, como `Files.WriteType`. |
| `Seek(Posição As Long) As Boolean` | Posiciona em bytes desde zero. `Append` grava sempre no fim. |
| `Flush()` / `Close()` | Descarrega a escrita / fecha o arquivo. O encerramento da execução também fecha os streams. |
| `IsOpen`, `Eof`, `Position` | Estado de abertura, fim da leitura e posição em bytes. Consultar não avança o cursor. |

A leitura aceita CRLF, LF e CR, inclusive a última linha sem separador. Um arquivo contendo apenas BOM conta como fim do texto; `ReadBytes` ainda pode ler os bytes do marcador. A leitura de texto retira o BOM inicial da codificação selecionada e converte o texto para o `Option String Code` do script. Cada linha pode ter até 1 MiB. Operações binárias são byte a byte conforme o layout, sem tradução de caracteres. I/O é síncrono, como em `Files`; para logs grandes, distribua o processamento ao longo de vários ciclos.

## Listagem

```vb
Dim nomes() As String
If Files.AppPath <> "" Then
    nomes = Files.Dir(Files.AppPath, "*.spie")
    For Each nome As String In nomes
        Debug.Print(Files.AppPath & nome)
    Next nome
End If
```

O exemplo `examples/Arquivos.spie` demonstra as raízes e a listagem. A seleção explícita de sobrescrita segue o modelo usado por `System.IO.File.Copy` e `java.nio.file.Files.copy`.
