# Force Feedback físico (`Joystick.HasFFB` e `Joystick.FFB`)

Exemplo executável: [`examples/Joystick_FFB.spie`](../examples/Joystick_FFB.spie).

## Modelo unificado com `VirtualJoy.FFB`

`Joystick.FFB` (tanto na instância padrão `Joystick` quanto em qualquer instância `As New Joystick`) compartilha o mesmo vocabulário, enums (`FfbAxis`, `FfbEffectKind`) e convenção de coordenadas de [`VirtualJoy.FFB`](JOYSTICK_OUTPUT_DESIGN.md#2-estado-de-force-feedback-recebido-virtualjoyffb):

- **Entrada (jogo → vJoy):** `VirtualJoy.FFB` (somente leitura, congelado antes do ciclo).
- **Saída (script → DirectInput):** `Joystick.FFB` (leitura e escrita, publicado no fim da Inicialização e de cada ciclo válido).
- **Direção:** `0°` aponta para cima (`ForceY = -1`), `90°` aponta para a direita (`ForceX = +1`).

No Windows, o backend pareia automaticamente cada controle físico SDL3 ao dispositivo DirectInput correspondente pelo caminho da interface HID (`SDL_GetJoystickPath` ↔ `DIPROP_GUIDANDPATH`), sem exigir configuração manual de GUID ou índice secundário.

## Descoberta e tolerância silenciosa

- `Joystick.HasFFB` (`Boolean`, somente leitura): `True` quando o controle físico vinculado à instância anuncia suporte a Force Feedback no DirectInput.
- `Joystick.DeviceHasFFB(Index)` (`Boolean`): consulta no inventário se o controle na posição 1-based `Index` anuncia suporte a FFB, sem precisar vincular antes.
- `Joystick.FFB.Supported` (`Boolean`): equivalente a `Joystick.HasFFB`.
- `Joystick.FFB.Supports(Kind As Long) As Boolean`: consulta se o controle físico suporta determinado `FfbEffectKind` (`Constant`, `Ramp`, `Square`, `Sine`, `Triangle`, `SawtoothUp`, `SawtoothDown`, `Spring`, `Damper`, `Inertia`, `Friction`, `Custom`).
- `Joystick.FFB.AxisCount` (`Long`): quantidade de eixos com atuador FFB (`0`, `1` ou `2`).
- **Tolerância silenciosa:** escritas em instâncias desvinculadas (`Attached = False`), desconectadas (`Connected = False`), em controles com `HasFFB = False`, em tipos não suportados por `Supports(Kind)` ou no segundo eixo (`ForceY` / `Condition(FfbAxis.Y)`) em hardware de 1 eixo são ignoradas silenciosamente pelo backend, sem interromper o ciclo nem gerar `LastError`.

## Força direta simplificada (persistente)

Para aplicar força constante sem gerenciar IDs de blocos:

```vb
If Joystick.HasFFB Then
    Joystick.FFB.ForceX = 0.5
    Joystick.FFB.ForceY = 0.0
End If
```

Também estão disponíveis `SetForce(X, [Y = 0])` e `SetForcePolar(Magnitude, Direction)`.

- `ForceX` e `ForceY` (`-1..+1`) **persistem entre ciclos** até o script alterá-los, chamar `StopAll()`/`Reset()`/`Clear()`, desvincular (`Detach()`), ou encerrar a execução (`F12`, erro fatal ou desconexão).
- `ForceMagnitude` e `ForceDirection` expõem o resumo polar da força direta configurada.

## Controle manual por `Effect(Id)`

Os blocos `1..255` espelham o modelo do `VirtualJoy.FFB.Effect(Id)` com suporte a `With` (inclusive em instâncias `As New Joystick`):

```vb
With Joystick.FFB.Effect(1)
    .Type = FfbEffectKind.Spring
    .DeadBand = 0.05
    .PositiveCoefficient = 0.6
    .NegativeCoefficient = 0.6
    .Condition(FfbAxis.Y).PositiveCoefficient = 0.4
    .Start(0) // 0 = infinito; padrão = 1 repetição
End With
```

| Membro | Semântica |
|---|---|
| `Type` | `FfbEffectKind` (`None`..`Custom`). |
| `Duration`, `Period` | Duração em ms (`-1` = infinito, padrão) e período em ms (`100` padrão). |
| `Magnitude`, `Direction`, `Phase`, `Gain`, `Offset` | Parâmetros escalares normalizados (`Magnitude`/`Offset` `-1..1`, `Gain` `0..1`, ângulos em graus). |
| `StartMagnitude`, `EndMagnitude` | Início e fim da rampa (`FfbEffectKind.Ramp`, `-1..1`). |
| `AttackLevel`, `AttackTime`, `FadeLevel`, `FadeTime` | Envelope (`0..1` e ms `>= 0`). |
| `Condition(FfbAxis.X/Y)` | `CenterOffset`, `DeadBand`, `PositiveCoefficient`, `NegativeCoefficient`, `PositiveSaturation`, `NegativeSaturation` (atalhos direto no efeito referem-se ao eixo X). |
| `Start([Loops = 1])`, `StartSolo([Loops = 1])`, `Stop()`, `Free()` | Controle do ciclo de vida do bloco (`Loops = 0` reproduz indefinidamente; `1..255` define repetições). |

## Controle global e segurança

- `Enabled` (`Boolean`, padrão `True`), `Paused` (`Boolean`, padrão `False`), `Gain` (`Double`, `0..1`, padrão `1.0`), `AutoCenter` (`Boolean`, padrão `False`), `StopAll()`, `Reset()` / `Clear()`.
- **Aquisição sob demanda:** a sessão exclusiva DirectInput (`DISCL_EXCLUSIVE | DISCL_BACKGROUND`) só é adquirida quando o script escreve em `Joystick.FFB` (ou `<Instancia>.FFB`), evitando bloquear o controle para outros programas quando FFB não é usado.
- **Troca de vínculo e `Detach()`:** chamar `Detach()` ou trocar o controle físico alvo libera imediatamente a sessão DirectInput anterior (`DISFFC_STOPALL` + `Unacquire()`).
- **Transacionalidade:** falhas em uma instrução (com `On Error Resume Next`) ou no ciclo revertem o staging de FFB via `OutputGuard` sem publicar estado parcial.
- **Pausa da IDE (`F5` pausado / breakpoint / `F8`):** pausa imediatamente os atuadores físicos (`DISFFC_PAUSE`) e retoma ao continuar (respeitando `Paused` do script).
- **Stop (`F12`), erro fatal ou desconexão:** envia `DISFFC_STOPALL`, descarrega todos os efeitos e chama `Unacquire()`.

## Evolução planejada (Fase 2 — Pass-through)

Por compartilhar o mesmo modelo de estado, IDs `1..255` e escalas com `VirtualJoy.FFB`, o encaminhamento direto (`Mirror` / `CopyFrom` de `VirtualJoy.FFB` para `Joystick.FFB`) poderá reconciliar efeitos diretamente sobre este mesmo backend sem alterar a API da Fase 1.
