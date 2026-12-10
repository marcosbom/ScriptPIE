# `Speech` — Síntese de Voz (TTS) e Reconhecimento de Voz (STT) Offline

Disponível a partir da **`v1.3.0`** como extensão nativa **`#Library "Speech.spx"`**, 100% offline e portátil em **Português (Brasil) (`pt-BR`)** e **Inglês (Estados Unidos) (`en-US`)**, sem depender de pacotes de voz ou reconhecimento instalados no Windows.

- **TTS (Síntese de voz neural):** `sherpa-onnx` (`v1.13.8`) com vozes Piper VITS 22.05 kHz (`pt_BR-faber-medium` e `en_US-lessac-medium`).
- **STT (Reconhecimento de voz em tempo real):** `Vosk` (`v0.3.45`) com streaming contínuo e gramática restrita de comandos (`vosk-model-small-pt-0.3` e `vosk-model-small-en-us-0.15`).
- **Snapshot automático por ciclo (`Cycle` hook do `SPX/1`):** o `Runtime` atualiza o snapshot do `Speech` automaticamente no início de cada ciclo do Loop — não é necessário chamar `Update()` manualmente.

---

## 1. Instalação do pacote de voz

Para usar `#Library "Speech.spx"`, a pasta `Library/` (do executável ou local do seu projeto `.spie`) precisa conter:

```text
Library/
├── Speech.spx
├── speech.dll
└── speech/
    ├── bin/
    │   ├── sherpa-onnx-c-api.dll
    │   ├── onnxruntime.dll
    │   ├── onnxruntime_providers_shared.dll
    │   ├── libvosk.dll
    │   └── espeak-ng-data/
    ├── stt/
    │   ├── pt-BR/
    │   └── en-US/
    └── tts/
        ├── pt-BR/
        └── en-US/
```

Você pode instalar extraindo o pacote separado **`ScriptPIE-1.3.0-speech-ptBR-enUS.zip`** na pasta do ScriptPIE, usando o pacote completo **`ScriptPIE-1.3.0-win-x64-full.zip`**, ou (a partir dos fontes) executando `python scripts/bootstrap_speech.py`.

---

## 2. Propriedades do objeto `Speech` (`Singleton`)

Inclua `#Library "Speech.spx"` na aba **Inicialização**. `Speech` é um singleton (não aceita `As New Speech`).

| Propriedade | Tipo | Acesso | Descrição |
|---|---|---|---|
| `Speech.Language` | `String` | Leitura / Escrita | Idioma ativo: `"pt-BR"` (padrão) ou `"en-US"`. Aceita também `"pt"`, `"en"`, `"pt_BR"`, `"en_US"`. |
| `Speech.Available` | `Boolean` | Leitura | `True` se o runtime e o modelo TTS do idioma ativo estiverem presentes. |
| `Speech.RecognizerAvailable` | `Boolean` | Leitura | `True` se o runtime e o modelo STT do idioma ativo estiverem presentes. |
| `Speech.Volume` | `Double` | Leitura / Escrita | Volume da fala TTS (`0..100`, padrão `100`). |
| `Speech.Rate` | `Double` | Leitura / Escrita | Velocidade da fala TTS (`0.5..2.0`, padrão `1.0`). |
| `Speech.Speaking` | `Boolean` | Leitura | `True` enquanto há fala sendo sintetizada ou tocada. |
| `Speech.Listening` | `Boolean` | Leitura / Escrita | Liga (`True`) ou desliga (`False`) a captura contínua do microfone. |
| `Speech.HasNewText` | `Boolean` | Leitura | `True` exatamente no ciclo em que uma nova frase final foi reconhecida. |
| `Speech.Text` | `String` | Leitura | Última frase final reconhecida (persiste até a próxima frase ou `Clear()`). |
| `Speech.PartialText` | `String` | Leitura | Texto parcial ao vivo enquanto o usuário ainda está falando. |
| `Speech.Confidence` | `Double` | Leitura | Confiança média (`0.0..1.0`) da última frase final reconhecida. |
| `Speech.MicLevel` | `Double` | Leitura | Nível instantâneo (`0.0..1.0`) do sinal entrando do microfone. |
| `Speech.LastError` | `String` | Leitura | Diagnóstico do último erro (vazio se sem erro). |

---

## 3. Métodos

### Síntese de Voz (TTS)
- **`Speech.Say(Texto As String, Optional Interromper As Boolean = False) As Boolean`**
  Sintetiza e fala em segundo plano sem travar o Loop. Com `Interromper = False` (padrão), enfileira falas; com `True`, interrompe a fala atual, limpa a fila e fala imediatamente.
- **`Speech.StopSpeaking()`**
  Interrompe a fala imediatamente e limpa a fila (também acionado automaticamente ao parar o script com **F12**).
- **`Speech.SaveWav(Texto As String, Arquivo As String) As Boolean`**
  Sintetiza o texto e grava um arquivo `.wav` PCM16 mono offline (útil para pré-gerar falas e reutilizar com `Sound`).

### Reconhecimento de Voz (STT)
- **`Speech.StartListening() As Boolean`** / **`Speech.StopListening()`**
  Inicia ou encerra a captura contínua do microfone padrão (16 kHz mono).
- **`Speech.SetGrammar(Comandos As String) As Boolean`**
  Define uma lista fechada de comandos separados por `|`, `;` ou quebra de linha (ex.: `"recarregar|granada|abrir mapa"`). Aumenta drasticamente a precisão e a velocidade em jogos/automação.
- **`Speech.AddCommand(Frase As String) As Boolean`**
  Adiciona um comando à gramática atual.
- **`Speech.ClearGrammar()`**
  Limpa a gramática restrita e retorna para ditado livre (vocabulário completo do idioma).
- **`Speech.Said(Frase As String, Optional ConfiancaMin As Double = 0.0) As Boolean`**
  Retorna `True` durante **todo o ciclo atual** se a frase/comando foi reconhecido (ignora acentos, pontuação e maiúsculas/minúsculas). Pode ser chamada várias vezes no mesmo ciclo sem consumir o evento; no ciclo seguinte volta para `False` automaticamente.
- **`Speech.RecognizeWav(Arquivo As String) As String`**
  Transcreve offline um arquivo `.wav` (PCM 8/16/24/32 ou Float32, mono ou estéreo), respeitando a gramática ativa e atualizando `Text`/`HasNewText`/`Confidence`.
- **`Speech.Clear()`**
  Limpa `Text`, `PartialText`, `Confidence` e a fila de frases pendentes.

---

## Exemplo rápido

```vb
// Inicializacao
#Library "Speech.spx"

Speech.Language = "pt-BR"
Speech.SetGrammar("recarregar|granada|abrir mapa|pausar")
Speech.StartListening()
Speech.Say("Controle por voz ativado.")

// Loop Principal
If Speech.Said("recarregar") Then
    Keyboard.R = True
    Speech.Say("Recarregando", True)
End If
If Speech.Said("granada") Then Keyboard.G = True
If Speech.Said("abrir mapa") Then Keyboard.M = True
```

Veja o painel completo interativo em `examples/Speech_Voz.spie`.
