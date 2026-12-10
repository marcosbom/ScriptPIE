# Objetos integrados — proposta de evolução

GlovePIE é a referência para interação com dispositivos e scripts que executam por ciclos; AutoIt, para automação da área de trabalho. A API do ScriptPIE usa propriedades para configuração e estado, métodos para operações, ajuda contextual e autopreenchimento.

## Objetivo de arquitetura: extensões `.spx`

Extrair os objetos abaixo para extensões compiladas separadamente do ScriptPIE. O modelo de instância faz parte do contrato de cada objeto e independe de ele ser uma extensão.

| Modelo | Objetos candidatos à extração |
|---|---|
| Serviço único | `Clipboard`, `Windows`, `Controls`, `Processes`, `Registry` |
| Com instâncias | `Http`, `UDP`, `Serial`, `HID`, `Json`, `Regex`, `Split`, `Profile`, `Stream`, `Filter`, `Mahony`, `Madgwick`, `Process` |

`Err`, `Debug`, `System`, `Timer`, `Thread` e `Worker` pertencem ao runtime. `List(Of ...)` e `Dictionary(Of ...)` permanecem no Core como tipos da linguagem, com suporte integrado a genéricos, indexação e iteração.

`Keyboard`, `Mouse`, `Joystick` e `Wiimote` têm contrato padrão e provedores de plataforma escolhidos pelo host.

`Files` permanece em avaliação: pode continuar integrado ou ser uma extensão padrão distribuída com o ScriptPIE. O exemplo abaixo ilustra o contrato de distribuição caso `Files` seja extraído.

O projeto usa `#Library "Nome.spx"` para carregar o manifesto na pasta **`Library`** ao lado do executável. O formato atual distingue objetos, funções e procedimentos pelo próprio manifesto, com DLL na mesma pasta; veja [o contrato SPX](PROJECT_CODE.md#bibliotecas-nativas-library). Migrar os objetos integrados para extensões continua sendo uma proposta.

## Extrações concluídas: DSP (`Filter`, `Mahony`, `Madgwick`), `Regex`, `Http` e `Profile`

`Filter`, `Mahony`, `Madgwick`, `Regex`, `Http` e `Profile` foram totalmente removidos do Core, do `WindowsBackend` e da IDE — sem shim, sem fallback automático e sem dependência de compilação/link em `pie_core` (eliminando inclusive `Qt6::Network` do núcleo e do executável principal). Sem `#Library "..."` na Inicialização, o script não conhece esses símbolos.

```text
Library/
  dsp.dll
  Filter.spx
  Mahony.spx
  Madgwick.spx
  regex.dll
  Regex.spx
  http.dll
  Http.spx
  profile.dll
  Profile.spx
```

Todos os manifestos usam exclusivamente `SPX/1` puro (`Object ... Default`, `Enum`, `Property Get/Let`, `Optional`, arrays zero-copy `ByVal`/`ByRef T()` → `(T*, int64_t)` e retorno `As T()` → `(const T**, int64_t*)`, `StringCode Unicode` em `Regex.spx`, `StringCode UTF8` em `Http.spx` e `Profile.spx`), com erro/cancelamento cooperativo via hooks genéricos `spx_last_error`/`spx_set_pulse` e autocompletar/formatação/ajuda dinâmicos na IDE gerados a partir dos manifestos ativos. `http.dll` usa WinHTTP nativo do Windows com TLS Schannel; `profile.dll` usa Win32 atômico em CP1252/CRLF. O antigo mecanismo `Builtin` e o carregador `pie_dsp_loader` foram eliminados. Veja [`DSP.spie`](../examples/DSP.spie), [`Filtros.spie`](../examples/Filtros.spie), [`Regex_Busca.spie`](../examples/Regex_Busca.spie), [`Configuracao_INI.spie`](../examples/Configuracao_INI.spie) e [`Perfil_Objeto.spie`](../examples/Perfil_Objeto.spie).

## Organização dos arquivos

A pasta irmã **`Include`** contém arquivos de código BASIC `.spi`, importados com `#Include "Nome.spi"`. O arquivo pode reunir módulos e classes.

`System.OS` fica como objetivo de API consultável pelo script. É útil para decidir quais strings de caminho e de porta entregar aos objetos, por exemplo `COM15` ou `/dev/ttyACM0`. Essa consulta não participa da seleção da variante binária do `.spx`.

## Regra de instâncias dos objetos integrados

- O nome integrado já está disponível no script. Quando o objeto tem estado próprio, sua instância padrão é criada no primeiro uso daquele runtime. Rotinas do mesmo runtime compartilham essa instância.
- Serviços de instância única, como `Files`, `Clipboard`, `Windows`, `Controls` e `Processes`, são chamados diretamente. Não aceitam `As New` nem atribuição por `Set`.
- Objetos que admitem várias instâncias, como `Profile`, `Regex`, `Filter` e `Thread`, também aceitam `As New Tipo` para criar uma instância independente. `As Tipo` declara uma referência vazia. Use `Set` para preenchê-la depois, compartilhar uma referência ou limpá-la (`Set Nome = Nothing`). Use `Is Nothing` para verificar se está vazia. O nome da instância padrão não pode ser reatribuído.
- Classes declaradas pelo projeto e coleções genéricas (`List(Of ...)`, `Dictionary(Of ...)`) têm construção explícita e também aceitam `Set`. O nome genérico, sem os tipos, não identifica uma instância. `Worker` é o contexto da tarefa corrente, não um tipo instanciável.

```vb
Filter.Factor = 0.20
Filter.Update(Joystick.X)

Dim EixoY As New Filter
Dim Cfg As Profile
Set Cfg = New Profile

Dim Atalho As Filter
Set Atalho = Filter  // referencia o filtro padrão, sem copiar o histórico
```

## Primeira entrega: Json e arquivos de texto

Disponível: veja [Json](JSON_API.md) e [Files](FILES_API.md#texto-com-codificação) para os contratos e limites.

```vb
Dim Dados As New Json
Dados.Parse("{""nome"":""Controle"",""sensibilidade"":1.5}")

Debug.Print(Dados.GetString("nome"))
Debug.Print(Dados.GetDouble("sensibilidade"))

Dados.SetDouble("sensibilidade", 2.0)
Files.WriteText(Caminho, Dados.Stringify(), "UTF-8", True)
```

- `Json` segue o modelo de `Regex`: instância integrada e `Dim ... As New Json` para documentos independentes. `Parse` aceita objetos e arrays, inclusive aninhados; o documento anterior só é trocado quando o texto inteiro é válido. `Stringify` gera JSON válido; formatação indentada pode ser opcional.
- Os métodos por chave atuam no objeto raiz e preservam nomes exatos. Os métodos `At` navegam e editam nós aninhados via JSON Pointer, com índices de array base zero. Chave ausente, `null` e tipo incompatível têm tratamento distinto; os getters `Long` preservam inteiros inclusive acima de 2^53.
- `Files.ReadText(Caminho [, Codificação])` e `Files.WriteText(Caminho, Texto [, Codificação [, Sobrescrever]])` convertem entre a codificação do arquivo e a `String` interna; UTF-8 é o padrão. O exemplo passa `True` para salvar novamente no mesmo caminho. Os métodos `ReadString` e `WriteString` disponíveis hoje operam sobre os bytes da representação interna.

## Automação e integração

Contrato inicial em discussão: [Clipboard, Windows, Controls e Processes](DESKTOP_AUTOMATION_DESIGN.md).

| Objeto | Primeira entrega útil |
|---|---|
| [`Clipboard`](CLIPBOARD_API.md) | Disponível: consulta de formatos com constantes VB6, texto Unicode, limpeza e exportação BMP/PNG. |
| [`Windows`](DESKTOP_AUTOMATION_DESIGN.md#2-windows) | Disponível: primeiro resultado por trecho de título, lista de janelas, janela ativa, PID, foco e geometria. |
| [`Controls`](CONTROLS_API.md) | Disponível: localizar controles Win32 por ID, consultar classe, ler ou alterar texto e acionar botões. |
| [`Processes` e `Process`](PROCESSES_API.md) | Disponíveis: descoberta por nome e PID no singleton; lançamento, acompanhamento e código de saída por instância. |
| [`Http`](HTTP_API_DESIGN.md) | Disponível como biblioteca SPX (`#Library "Http.spx"`, `Library/http.dll` via WinHTTP): `Send(Método, URL, Corpo)`, cabeçalhos e status, HTTPS/Schannel e execução em segundo plano. Inclui `PUT`, `PATCH`, `DELETE`, `HEAD` e `OPTIONS`, além de `GET` e `POST`. |
| [`Thread` e `Worker`](THREADS_DESIGN.md) | Disponível: tarefa isolada com pausa, parada, cancelamento cooperativo e filas. `Worker` dá acesso à execução corrente na função de entrada. |
| [`Timer`](TIMER_DESIGN.md) | Disponível: cronômetro e callback periódico ao fim do Loop Principal. |
| [`UDP`](UDP_DESIGN.md) | Disponível: envio binário/texto, broadcast e listener com fila FIFO por instância. |
| `Gui` | Criar janelas próprias do script com botão, texto e campo de edição. O Loop consome eventos como clique ou fechamento, sem um segundo laço de interface no script. |
| `SQLite` | Abrir um arquivo local, executar comandos e consultar com parâmetros vinculados; transações para gravações em lote. |

Exemplo de integração: ler a configuração em JSON, exibir a sensibilidade em uma `Gui` e copiar o perfil selecionado com `Clipboard.SetText(Dados.GetString("nome"))`.
