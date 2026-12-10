# `Audio` e `Sound` — Controle de Áudio do Windows e Mixer Polifônico

Disponível a partir da **`v1.2.0`**, 100% nativo no Windows (Core Audio / WASAPI + Media Foundation dinâmico + mixer polifônico em thread dedicada, sem travar o loop cíclico de 60+ FPS).

---

## 1. Objeto `Audio` (serviço único)

`Audio` é um singleton integrado (não aceita `As New Audio`).

### Propriedades

| Propriedade | Tipo | Acesso | Descrição |
|---|---|---|---|
| `Audio.Available` | `Boolean` | Leitura | Indica se há um dispositivo padrão de saída de áudio ativo no Windows. |
| `Audio.Volume` | `Double` | Leitura / Escrita | Volume mestre do Windows (`0..100`). |
| `Audio.Muted` | `Boolean` | Leitura / Escrita | Estado mudo do dispositivo de saída padrão. |
| `Audio.Peak` | `Double` | Leitura | Medidor VU ao vivo (`0.0..1.0`) da saída de áudio padrão. |
| `Audio.DeviceName` | `String` | Leitura | Nome amigável do dispositivo de saída padrão. |
| `Audio.MicAvailable` | `Boolean` | Leitura | Indica se há um microfone padrão ativo. |
| `Audio.MicVolume` | `Double` | Leitura / Escrita | Volume do microfone padrão (`0..100`). |
| `Audio.MicMuted` | `Boolean` | Leitura / Escrita | Estado mudo do microfone padrão. |
| `Audio.MicPeak` | `Double` | Leitura | Medidor VU ao vivo (`0.0..1.0`) do microfone (útil para gatilhos por voz/palma). |
| `Audio.MicDeviceName` | `String` | Leitura | Nome amigável do microfone padrão. |
| `Audio.ActiveVoices` | `Long` | Leitura | Quantidade de vozes atualmente em reprodução no mixer do ScriptPIE. |
| `Audio.LastError` | `String` | Leitura | Diagnóstico da última operação de áudio (vazio se sem erro). |

### Métodos

- **`Audio.AppVolume(Target As Any) As Double`**
  Consulta o volume (`0..100`) da sessão de áudio de um aplicativo pelo nome do executável (ex.: `"spotify.exe"` ou `"spotify"`, sem diferenciar maiúsculas) ou pelo `PID` inteiro. Retorna `-1` se o aplicativo não tiver sessão de áudio ativa.
- **`Audio.SetAppVolume(Target As Any, Volume As Double) As Boolean`**
  Ajusta o volume (`0..100`) de todas as sessões de áudio correspondentes ao executável ou `PID`.
- **`Audio.AppMuted(Target As Any) As Boolean`**
  Retorna `True` se a sessão correspondente estiver em mudo.
- **`Audio.SetAppMuted(Target As Any, Muted As Boolean) As Boolean`**
  Ativa ou desativa o mudo da sessão correspondente.
- **`Audio.Play(File As String, Optional Volume As Double = 100, Optional Pan As Double = 0) As Boolean`**
  Decodifica e toca imediatamente um arquivo **WAV** (PCM 8/16/24/32 bits ou Float32) ou **MP3/M4A/WMA/FLAC** (via Windows Media Foundation) em segundo plano, sem bloquear o Loop. Múltiplos sons tocam simultaneamente (até 64 vozes).
- **`Audio.Beep(Optional Frequency As Double = 880, Optional DurationMs As Double = 150, Optional Volume As Double = 50, Optional Wave As Long = AudioWave.Sine) As Boolean`**
  Gera e toca imediatamente um tom sintetizado com rampa anti-clique de 5 ms.
- **`Audio.PlayPCM(ByRef Samples() As Short, SampleRate As Long, Optional Channels As Long = 1, Optional Volume As Double = 100, Optional Pan As Double = 0) As Boolean`**
  Toca diretamente um buffer `Short()` PCM16 da memória (`SampleRate` de `4000..192000`, `Channels` `1` ou `2`).
- **`Audio.StopAll()`**
  Interrompe todas as vozes ativas imediatamente. Também é acionado automaticamente ao parar o script (**F12**) ou em erro fatal.

### Enum `AudioWave`

- `AudioWave.Sine` (`0`)
- `AudioWave.Square` (`1`)
- `AudioWave.Saw` (`2`)
- `AudioWave.Triangle` (`3`)

---

## 2. Classe `Sound` (`Dim Som As New Sound`)

Para faixas de música, loops ou efeitos reutilizáveis com controle individual de volume, pan, velocidade/pitch e posição.

### Propriedades

| Propriedade | Tipo | Acesso | Descrição |
|---|---|---|---|
| `Volume` | `Double` | Leitura / Escrita | Volume individual (`0..100`, padrão `100`). |
| `Pan` | `Double` | Leitura / Escrita | Balanço estéreo (`-100` esquerda, `0` centro, `+100` direita). |
| `Speed` | `Double` | Leitura / Escrita | Velocidade/pitch (`0.25..4.0`, padrão `1.0`). |
| `Looping` | `Boolean` | Leitura / Escrita | Repetição contínua (pode ser alterada durante a reprodução). |
| `Position` | `Double` | Leitura / Escrita | Posição atual em segundos (aceita atribuição para *seek*). |
| `Playing` | `Boolean` | Leitura | `True` enquanto estiver tocando (não pausado). |
| `Paused` | `Boolean` | Leitura | `True` enquanto estiver pausado. |
| `Loaded` | `Boolean` | Leitura | `True` se houver áudio carregado. |
| `Duration` | `Double` | Leitura | Duração total em segundos. |
| `SampleRate` | `Long` | Leitura | Taxa de amostragem em Hz. |
| `Channels` | `Long` | Leitura | Quantidade de canais (`1` mono, `2` estéreo). |
| `LastError` | `String` | Leitura | Diagnóstico do último erro da instância. |

### Métodos

- `Load(File As String) As Boolean`
- `LoadPCM(ByRef Samples() As Short, SampleRate As Long, Optional Channels As Long = 1) As Boolean`
- `Play(Optional Looping As Boolean = False) As Boolean`
- `Pause()`, `Resume()`, `Stop()`, `Close()`

---

## Exemplo rápido

```vb
// Inicializacao
Public Efeito As New Sound
Dim Onda(0 To 4409) As Short
Dim I As Long
For I = 0 To 4409
    Onda(I) = (Short)(Sin(TWO_PI * 440.0 * I / 44100.0) * 16000.0)
Next I
Efeito.LoadPCM(Onda(), 44100, 1)

// Loop Principal
If Pressed(Keyboard.F1) Then Audio.Beep(880, 120, 40, AudioWave.Sine)
If Pressed(Keyboard.F2) Then Efeito.Play()
If Pressed(Keyboard.M) Then Audio.Muted = Not Audio.Muted
If Audio.MicPeak > 0.35 Then Debug.Print("Som detectado no microfone!")
```

Veja o exemplo completo interativo com painel `Gui` em `examples/Audio_Controle.spie`.
