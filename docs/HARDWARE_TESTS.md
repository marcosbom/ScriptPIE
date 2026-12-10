# Validação física de serial, HID e controles — 13/11/2026

## Bancada e separação do produto

ATmega32U4 com display ST7920, conectado diretamente ao PC com o cabo novo. Arduino, display, protocolos de teste e firmware permanecem externos ao ScriptPIE. A API serial do produto é genérica; os controles são lidos pelo backend Windows/SDL. O ensaio Raw HID usa Win32/Bridge e não representa uma API BASIC HID já implementada.

Backup integral anterior aos testes: `C:\_Arduino\ScriptPIE_SerialTest\diagnostics\hardware-tests-before.hex`, 32768 bytes, SHA256 dos bytes da flash `185a87f24e7f520bdcf37dcfa854c25f29d515b2a5aa6d603bd5d8364807b599`. A cópia de restauração contém apenas a região de aplicação; bootloader e fontes originais RawHID/SuperIO.h foram preservados.

## Serial binária pelas funções BASIC

Firmware externo SERIAL_TEST/1, em `C:\_Arduino\ScriptPIE_SerialTest`. Executável manual `pie_serial_hardware_tests.exe COM4`, programa BASIC compilado com SerialServices Windows real.

- Eco de 256, 4096 e 65536 bytes: total de **69888 bytes** em cada sentido.
- Todos os valores 0..255, incluindo NUL e bytes não UTF-8.
- Escritas em segmentos de até 997 bytes, com offsets e reutilização de array Byte.
- Leituras fragmentadas de 1, 7, 64 e 511 bytes.
- Comparação exata de todos os bytes, sem perda ou duplicação.
- STATUS da placa confirmou RX=69888, TX=69888 e pending=0.
- Display confirmou SERIAL BINARIO OK.
- Encerramento liberou a COM para reabertura imediata.

Resultado: **69984 verificações físicas aprovadas**. Os tempos registrados incluem a espera do controlador de testes e não são um benchmark da velocidade máxima da serial.

## Raw HID

Primeiro, com o firmware original do usuário: 64 relatórios, cada um com 64 bytes de payload, total de 4096 bytes, retornaram idênticos. O buffer do Windows tem 65 bytes: byte inicial 0 para report ID não numerado, seguido dos 64 bytes de dados.

Com o firmware externo DEVICE_TEST/1:

- Mais 64 relatórios/4096 bytes por Win32 overlapped, comparados integralmente.
- Quatro ciclos SetFeature/GetFeature, com dados 00/FF, FF/00, A5/5A e 00/00.
- Report ID zero tratado explicitamente; feature de 2 bytes usa buffer Windows de 3 bytes.
- Leitura sem dados retorna timeout controlado; as operações seguintes continuam funcionando.

Um ensaio automatizado pelo Bridge ficou pendente em `awaiting_helper`, sem I/O ativo no helper. A sessão foi fechada e o teste completo do novo firmware foi concluído diretamente por Win32. Essa ocorrência não foi atribuída ao transporte do ScriptPIE. Evidências: `rawhid-baseline-verification.json` e `rawhid-native-verification.json` na pasta externa de diagnósticos.

## Controles físicos no backend Windows e no BASIC

Firmware externo `C:\_Arduino\ScriptPIE_DeviceTest\ScriptPIE_DeviceTest.ino` expõe quatro coleções HID independentes:

- Dois joysticks simples: 16 botões e três eixos de 8 bits.
- Dois estendidos: 32 botões, três eixos de 16 bits, três de 8 bits e POV.
- Canal serial de comando separado e Raw HID de eco.

O teste manual `pie_controller_hardware_tests.exe COM13` usa WindowsBackend real, Runtime BASIC e relatórios emitidos fisicamente pela placa. Atualização de controles em aproximadamente 16 ms, como a coleta da IDE.

Verificado:

- Independência das quatro coleções, sem misturar estados.
- Todos os 16/32 botões, inclusive o bit 31.
- Normalização dos eixos, extremos e centro; quantização própria de cada largura.
- Oito direções do POV e posição neutra.
- Pressed/PressCount/ReleaseCount/HeldTime físicos, sem consumo pelas consultas comuns do monitor.
- Doze pulsos completos de 25 ms, espaçados em 55 ms, preservados em snapshots BASIC de 100 ms. Com a pressão comandada anterior, contadores finais 13/13.
- Mapeamento de botão físico para F24 por SendInput, exclusão da saída sintética da entrada física e liberação ao desconectar.
- Desconexão por reset USB, neutralização dos estados, reconexão e ausência de transições fictícias.

Resultado final: **449 verificações físicas aprovadas**.

## Correção encontrada: slots na reconexão

Antes da correção, a primeira conexão usava Joystick1..4 e a reconexão gerava Joystick5..8, pois o backend tratava o novo SDL instance ID como um novo dispositivo.

O backend passou a associar a coleção ao caminho físico fornecido por SDL/Windows. Ao reencontrar o mesmo caminho em um registro desconectado, reutiliza seu slot e reinicializa a linha de base dos botões.

Após a correção, SDL IDs 1..4 passaram a 5..8, mas os objetos BASIC permaneceram **Joystick1..4**. Identificadores SDL continuam temporários. Não há associação apenas por nome/VID/PID, nem fusão de dispositivos sem caminho identificável.

A garantia vale durante a vida do mesmo backend e para o mesmo caminho de coleção. Troca de porta, firmware ou identidade USB pode criar outro caminho. Não foi criado um arquivo de mapeamento persistente entre execuções da IDE.

## Regressões e reprodução

As 31 suítes normais passaram após a correção de slots em 13/11/2026. Os dois testes de hardware são alvos manuais do CMake e não entram no CTest/verify sem equipamento. Verificação do portátil extraído acompanha a publicação.

Em 17/11/2026, a suíte `windows_backend` passou na DELL com uma regressão para dois joysticks virtuais SDL com o mesmo nome e configuração. Ela verifica slots, eixos e bordas independentes, duas saídas de teclado via `SendInput` que não realimentam a captura e a neutralização do slot removido sem inventar um evento de soltura. Ao publicar o próximo snapshot a partir do backend e do Runtime BASIC, só a saída do mapeamento removido é liberada.

Para repetir na sessão interativa do Windows, use `ctest --test-dir build -R "^windows_backend$" --output-on-failure` com o alvo compilado e as DLLs disponíveis junto ao executável. O teste usa F23/F24 e move o cursor brevemente.

O complemento de bancada usa dois controles físicos independentes, de fabricantes diferentes: manter um botão em um enquanto se aciona e desconecta o outro, confirmar entradas e bordas por slot, verificar que as teclas simuladas não aparecem na captura e reconectar na mesma porta para conferir o reaproveitamento do slot.

Artefatos externos: `C:\_Arduino\ScriptPIE_SerialTest\diagnostics`.

- `serial-physical-acceptance.json`.
- `rawhid-baseline-verification.json`.
- `rawhid-native-verification.json`.
- `controller-physical-previous-1.json`: falha inicial de slots.
- `controller-physical-acceptance.json`: aprovação após correção.

O DEVICE_TEST/1 utiliza uma cópia de SuperIO.h exclusiva da bancada: máximo lógico de bytes corrigido para 255, tratamento efetivo de features na interface correta e Null State do POV. Essas alterações não modificam o header original do usuário nem impõem um protocolo ao produto.
