# Supressão de teclado físico (`Keyboard.Block`)

O ScriptPIE permite suprimir (bloquear) teclas físicas selecionadas — ou o teclado inteiro — para o Windows e outros aplicativos, enquanto o próprio script continua lendo normalmente essas teclas via **Raw Input** e enviando saídas virtuais (`Keyboard.X = True`) **sem se autobloquear**.

---

## Como funciona (sem driver e sem autobloqueio)

- **100% portátil (user-mode):** utiliza um hook leve `WH_KEYBOARD_LL` em thread dedicada, instalado **somente sob demanda** quando o script usa bloqueio pela primeira vez. Scripts que não chamam `Keyboard.Block` / `Keyboard.BlockAll` não instalam nenhum hook.
- **Leitura física preservada:** a leitura do ScriptPIE (`Keyboard.A`, `Pressed(Keyboard.A)`, `HeldTime(Keyboard.A)`) usa Raw Input, que continua recebendo o teclado físico mesmo quando a tecla está bloqueada para o Windows.
- **Zero autobloqueio (diferente do `BlockInput` do AutoIt):** toda tecla enviada pelo próprio ScriptPIE via `SendInput` leva o marcador interno `dwExtraInfo = 0x50494531` com a flag `LLKHF_INJECTED`. O hook reconhece esse marcador e **sempre deixa passar** as saídas do próprio ScriptPIE, enquanto o Raw Input ignora esse mesmo marcador para evitar eco. Assim, é possível fazer remapeamento cruzado (`A ↔ B`) até com `Keyboard.BlockAll()` ativo!
- **Sem teclas presas:** se uma tecla já estava pressionada antes do bloqueio ser ativado, o evento de soltura (`KeyUp`) continua passando para o Windows. O hook só suprime o `KeyUp` das teclas cujo `KeyDown` foi efetivamente suprimido.

---

## API

Todos os métodos e a propriedade abaixo vivem diretamente no objeto `Keyboard` e podem ser usados tanto na aba **Inicialização** quanto no **Loop Principal** (ou em `Sub`/`Function`, exceto dentro de `Worker`).

| Membro | Assinatura | Descrição |
|---|---|---|
| `Keyboard.Block` | `Keyboard.Block(Teclas As String)` | Adiciona uma ou mais teclas físicas à lista de bloqueio. Aceita nomes separados por vírgula ou espaço (case-insensitive), ex.: `"W, A, S, D, Space"`. |
| `Keyboard.Unblock` | `Keyboard.Unblock(Teclas As String)` | Remove uma ou mais teclas da lista de bloqueio. Quando `BlockAll()` estiver ativo, cria exceções (ex.: `Keyboard.Unblock("Escape, Tab")`). |
| `Keyboard.BlockAll` | `Keyboard.BlockAll()` | Bloqueia todas as teclas físicas do Windows, exceto `F12` e eventuais exceções abertas com `Unblock(...)`. |
| `Keyboard.UnblockAll` | `Keyboard.UnblockAll()` | Limpa toda a lista de bloqueio (e exceções) e libera o teclado físico imediatamente. |
| `Keyboard.IsBlocked` | `Keyboard.IsBlocked(Tecla As String) As Boolean` | Retorna `True` se a tecla física estiver bloqueada no estado atual. `F12` retorna sempre `False`. |
| `Keyboard.BlockedKeys` | `String` (somente leitura) | Resumo canônico das teclas bloqueadas (também visível no **Watch**): `""`, `"A,D,S,Space,W"`, `"*"` ou `"* (-Escape,-Tab)"`. |

### Nomes aceitos e modificadores agregados

Os nomes seguem exatamente o catálogo de `Keyboard` (`A..Z`, `0..9`, `F1..F24`, `Space`, `Enter`, `Escape`, `Tab`, `Backspace`, `Left`/`Right`/`Up`/`Down`, `LeftShift`/`RightShift`, `LeftCtrl`/`RightCtrl`, `LeftAlt`/`RightAlt`, `LeftWin`/`RightWin`, `Numpad0..9`, `NumpadAdd`, `Comma`, `Period`, etc.).

- **`Shift`**, **`Ctrl`** e **`Alt`** expandem automaticamente para ambos os lados (`Left*` e `Right*`):
  - `Keyboard.Block("Shift")` bloqueia `LeftShift` e `RightShift`.
  - `Keyboard.IsBlocked("Shift")` retorna `True` somente quando ambos os lados estão bloqueados.
- **`F12` nunca pode ser bloqueada:** chamar `Keyboard.Block("F12")` gera **Erro 5** (`InvalidArgument`) sem alterar a lista atual.
- **Validação atômica:** qualquer nome desconhecido ou lista vazia gera **Erro 5** sem aplicar alterações parciais. Com `On Error Resume Next`, o estado anterior é preservado integralmente.

---

## Segurança e ciclo de vida

- **`F12` e `Ctrl+Alt+F12` sempre funcionam:** mesmo com `Keyboard.BlockAll()` ativo, `F12` nunca é suprimida e o hook monitora `Ctrl` + `Alt` físicos para que `Ctrl+Alt+F12` desative o bloqueio instantaneamente e acione a parada global da IDE.
- **Pausa do depurador:** ao pausar em um breakpoint (`F8`/`F5`), o bloqueio é suspenso automaticamente para você usar a IDE normalmente, e retomado ao continuar.
- **Parada / erro / fechamento:** ao parar o script (`F12`, erro em execução ou fechar a janela), o hook é desinstalado e o teclado físico volta ao normal imediatamente.

---

## Exemplos

### 1. Trocar `A` e `B` sem vazar a tecla original

```vb
' Aba Inicialização:
Keyboard.Block("A, B")

' Aba Loop Principal:
Keyboard.B = Keyboard.A
Keyboard.A = Keyboard.B
```

### 2. Bloquear tudo menos `Escape` e `Tab`

```vb
' Aba Inicialização:
Keyboard.BlockAll()
Keyboard.Unblock("Escape, Tab")
```

### 3. Alternar bloqueio dinamicamente no Loop

```vb
If Pressed(Keyboard.F10) Then
    If Keyboard.IsBlocked("Space") Then
        Keyboard.Unblock("Space")
    Else
        Keyboard.Block("Space")
    End If
End If
```

Veja o projeto pronto em `examples/Keyboard_Block.spie`.
