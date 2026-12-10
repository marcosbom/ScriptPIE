# Automação do Windows — proposta para a primeira entrega

`Clipboard`, `Windows`, `Controls` e `Processes` são serviços integrados, como `Files` e `Registry`. Os scripts os usam diretamente. O compilador e a IDE conhecem as assinaturas; a integração com o Windows fica no backend. Na primeira entrega, as operações partem do runtime principal; o Watch inspeciona valores já lidos pelo script.

## 1. Clipboard

Implementado em [CLIPBOARD_API.md](CLIPBOARD_API.md). A API adotada usa `GetFormat`, `SetText`, `GetText`, `SavePicture` e `Clear`, com os identificadores de formato do VB6.

## 2. Windows

`Hwnd` é um `Long` opaco. `List`, `Find` e `FindAll` consideram janelas de nível superior visíveis; omitir o PID ou informar `0` significa sem filtro. A busca por título aceita um trecho em qualquer posição, sem distinguir maiúsculas de minúsculas. Um trecho vazio não filtra por título. `Find` e `FindAll` seguem a mesma ordem de enumeração do Windows.

| Membro | Contrato |
|---|---|
| `Windows.Active() As Long` | Janela em primeiro plano, ou `0` se ausente. |
| `Windows.List([Pid As Long = 0]) As Long()` | Snapshot dos handles das janelas visíveis, opcionalmente filtrados pelo PID. |
| `Windows.Find(Trecho As String [, Pid As Long = 0]) As Long` | Retorna o primeiro handle cujo título contém o trecho, ou `0` se não houver correspondência. |
| `Windows.FindAll(Trecho As String [, Pid As Long = 0]) As Long()` | Lista todas as janelas que correspondem ao trecho e ao filtro de PID. Sem correspondência, retorna um array vazio. |
| `Windows.Title([Hwnd As Long]) As String` | Título da janela indicada ou da janela ativa quando omitido. Se não houver janela ativa, retorna `""`; uma janela pode ter título vazio. |
| `Windows.ProcessId([Hwnd As Long]) As Long` | PID do dono da janela indicada ou ativa. Sem janela ativa, retorna `0`. |
| `Windows.Exists(Hwnd As Long) As Boolean` | Verifica se o handle ainda identifica uma janela. `0` retorna `False`. |
| `Windows.GetRect(ByRef X As Long, ByRef Y As Long, ByRef Largura As Long, ByRef Altura As Long [, Hwnd As Long]) As Boolean` | Lê o retângulo externo da janela indicada ou ativa, em pixels de tela. Sem janela ativa, retorna `False` e preserva os quatro argumentos. |
| `Windows.GetClientRect(ByRef X As Long, ByRef Y As Long, ByRef Largura As Long, ByRef Altura As Long [, Hwnd As Long]) As Boolean` | Lê a área cliente (sem moldura/título) em coordenadas de tela. Sem janela ativa, retorna `False` e preserva os argumentos. |
| `Windows.GetMonitorRect(ByRef X As Long, ByRef Y As Long, ByRef Largura As Long, ByRef Altura As Long [, Hwnd As Long]) As Boolean` | Lê o retângulo completo do monitor onde a janela está (ou do monitor principal quando `Hwnd` é omitido). |
| `Windows.Activate(Hwnd As Long) As Boolean` | Pede foco e indica se a janela ficou em primeiro plano. Retorna `False` se o Windows recusar. |
| `Windows.Move(Hwnd As Long, X As Long, Y As Long, Largura As Long, Altura As Long) As Boolean` | Solicita mover e redimensionar sem tomar foco. `True` indica que o Windows aceitou a solicitação. X/Y aceitam coordenadas negativas; largura e altura devem ser positivas. |
| `Windows.SetBorderless(Hwnd As Long, Ativo As Boolean) As Boolean` | Remove (`True`) ou restaura (`False`) bordas e barra de título (`GWL_STYLE` e `GWL_EXSTYLE`) com `SWP_FRAMECHANGED`, preservando os estilos originais enquanto a janela existir. |
| `Windows.SetTopMost(Hwnd As Long, Ativo As Boolean) As Boolean` | Alterna a janela entre `HWND_TOPMOST` (`True`) e `HWND_NOTOPMOST` (`False`) sem mover, redimensionar ou roubar foco. |
| `Windows.GetStyle(Hwnd As Long) As UInteger` / `Windows.SetStyle(Hwnd As Long, Estilo As UInteger) As Boolean` | Lê ou grava os bits de `GWL_STYLE` (aplicando `SWP_FRAMECHANGED` na gravação). |
| `Windows.GetExStyle(Hwnd As Long) As UInteger` / `Windows.SetExStyle(Hwnd As Long, Estilo As UInteger) As Boolean` | Lê ou grava os bits de `GWL_EXSTYLE` (aplicando `SWP_FRAMECHANGED` na gravação). |
| `Windows.SetState(Hwnd As Long, Estado As Long) As Boolean` | Altera o estado da janela usando `WindowState.Hide`, `Show`, `Minimize`, `Maximize` ou `Restore`. |
| `Windows.SetOpacity(Hwnd As Long, Alfa As Byte) As Boolean` | Define a opacidade da janela (`0..255`), habilitando `WS_EX_LAYERED` automaticamente. |

Nas consultas com `Hwnd` opcional, apenas omitir o argumento seleciona a janela ativa. Passar `0` explicitamente é um handle inválido, assim como um handle que deixou de existir; a operação gera erro `52`, salvo `Exists`, que retorna `False`. `Activate` e `Move` exigem alvo explícito.

Handles são revalidados nas operações; a validade do número por si só não prova que ele ainda pertence à mesma janela se o alvo foi fechado e recriado. `ProcessId` permite conferir a identidade quando o script guardar um handle entre ciclos.

O exemplo `examples/Windows.spie` mostra o título ativo e os resultados de uma busca no Watch. O teste `windows_desktop` exercita busca, filtros, título e geometria em um desktop isolado.

## 3. Controls

Implementado em [CONTROLS_API.md](CONTROLS_API.md) para controles Win32 com handle próprio: listagem de descendentes, busca por ID, classe, texto e clique. O teste `controls_windows` usa uma janela auxiliar em outro processo, num desktop isolado. Seleção por acessibilidade (UIA/MSAA) pode ser uma etapa separada.

## 4. Processes

Implementado em [PROCESSES_API.md](PROCESSES_API.md): `Processes` descobre PIDs com `List` e `Find`; `Process` lança ou acompanha um alvo por instância, mantendo seu handle.

Próxima etapa em discussão: [inventário e controle de processos do sistema](PROCESSES_SYSTEM_DESIGN.md), incluindo afinidade e término por PID.

## Sequência de entrega

1. `Clipboard`: fechar a semântica de ausência, texto vazio, Unicode e contenção.
2. `Windows`: validar descoberta por título/PID, handles inválidos, foco recusado e posições em tela.
3. `Controls`: usar o mesmo fixture para localizar um campo e acionar um botão; verificar o limite de espera.
4. `Processes`: iniciar o fixture, encontrar a janela pelo PID, mudar o texto, acionar o botão e ler o código de saída pelo Loop.

Em cada etapa: backend injetável para testes do Core, prova Win32 na DELL, formatação/autocomplete/ajuda na IDE e um exemplo `.spie`. Preparar o teste integrado com o fixture em vez de depender das janelas que estiverem abertas na área de trabalho.
