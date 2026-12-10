# Controls — controles Win32

`Controls` é um serviço global do runtime principal. Use `Windows.Find` para obter a janela e `Controls.FindById` para localizar o controle. Os handles são `Long` opacos; se a janela for recriada, localize os controles novamente.

| Método | Contrato |
|---|---|
| `Controls.List(Janela As Long) As Long()` | Snapshot dos handles descendentes, inclusive controles aninhados e ocultos. Não inclui a própria `Janela`. Array base zero; sem descendentes, `.Length` vale `0`. |
| `Controls.FindById(Janela As Long, Id As Long) As Long` | Busca pelo ID Win32 em toda a árvore. Retorna `0` se ausente; se mais de um controle tiver esse ID, gera erro `5`. O ID tem faixa de inteiro assinado de 32 bits. |
| `Controls.Id(Hwnd As Long) As Long` | Retorna o ID Win32 do controle. |
| `Controls.ClassName(Hwnd As Long) As String` | Retorna a classe Win32, por exemplo `Edit` ou `Button`. |
| `Controls.GetText(Hwnd As Long) As String` | Lê texto Unicode de `Edit`, `Button` ou `Static` textual. String vazia é um resultado válido. Classe incompatível, recusa ou prazo excedido gera erro `57`. |
| `Controls.SetText(Hwnd As Long, Texto As String) As Boolean` | Envia texto a um controle compatível. `True` confirma que o controle aceitou o texto; `False` indica operação não confirmada. Aceita texto vazio; NUL interno gera erro `5`. |
| `Controls.Click(Hwnd As Long) As Boolean` | Envia `BM_CLICK` a um `Button` habilitado, sem mover o cursor. `True` confirma a entrega da mensagem; a aplicação pode ainda não ter realizado a ação. Alguns diálogos precisam estar ativos. |

Handle `0`, inexistente ou de janela de nível superior onde se espera um controle gera erro `52`. `GetText`, `SetText` e `Click` se destinam a controles de **outro processo**, com prazo de até 200 ms por mensagem; as permissões do Windows continuam valendo. Após um timeout, a mensagem pode já estar sendo processada, então `False` não autoriza repetir uma ação automaticamente. O limite de texto é 32.767 unidades UTF-16. Elementos sem `HWND`, como partes de interfaces de navegador, não são cobertos por esta API.

## Exemplo

Execute `build\bin\pie_controls_tests.exe --fixture` para abrir a janela auxiliar (use o runtime de desenvolvimento preparado por `scripts\verify.py`). Abra `examples/Controls.spie` na IDE e execute o script. No Watch, veja os handles e a quantidade de controles; pressione `I` para escrever no campo, clicar em **Confirmar** e ler o resultado.

A suíte `controls_windows` lança a mesma janela em um desktop isolado e verifica busca por ID, controles aninhados, texto vazio e Unicode, clique e timeout sem usar o cursor nem o desktop ativo.
