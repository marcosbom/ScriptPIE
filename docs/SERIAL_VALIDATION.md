# Serial inicial — validação em 13/11/2026

## Atualização — ensaio binário físico concluído

Após o autor autorizar a retomada com a conexão USB direta e cabo novo, o teste físico de eco passou em 69984 verificações: 69888 bytes em cada sentido, todos os valores 0..255, leituras fragmentadas e offsets. A placa confirmou as contagens e a COM foi liberada ao terminar. O histórico inicial abaixo foi mantido; o adiamento inicial foi superado. Relatório completo: HARDWARE_TESTS.md.

## Software

- 93 verificações de Core: lista/metadados, configuração/opcionais, tipos, faixas, Byte com NUL e bytes 128..255, String UTF-8/CP1252, campos packed, ByVal, identificadores, falha assíncrona, On Error e fechamento.
- Backend Windows: enumeração real de COM1/COM2/COM8, metadados e erros de nomes/abertura.
- 31 suítes de regressão aprovadas, incluindo as duas novas serial_core/serial_windows e o smoke integrado da IDE. O teste de SendInput exigiu nova execução com o desktop disponível; o resultado inicial foi preservado em build/verification-serial-first-attempt.json.
- O smoke abre Serial_Portas.spie, verifica variáveis/Watch, assinatura OpenSerial e recuperação do erro 52.

## Bancada física inicial com firmware existente

Placa USB 2341:8037, COM8, firmware VISION/2; c922 disponível em 1280x720/30 FPS. Sem acionamento de motor.

O executável de teste compilou e executou um programa BASIC com SerialServices Windows real. OpenSerial(COM8,115200), WriteSerial de String e de array Byte, ReadSerial e fechamento/reabertura passaram:

- HELLO retornou a identidade VISION/2.
- STATUS confirmou estado IDLE.
- MOTOR_QUERY informou zero pulsos.
- SHOW 1000001 TEXT ScriptPIE SERIAL OK retornou ACK SHOWN.
- O fechamento da execução liberou a porta para reabertura imediata; controle RTS e Close também passaram.

São 23 verificações no teste Windows com a bancada, além das 93 do Core. Comandos textuais trafegaram tanto por String quanto por array Byte; isso não é ensaio físico de todos os 256 valores de byte.

Na IDE real, uma sessão isolada do exemplo Serial_Terminal enviou HELLO no primeiro ciclo: Watch confirmou porta lógica 1, Conectada=True, ErroWindows=0, 6 bytes enviados e 113 recebidos; o Log mostrou a identidade VISION/2 completa. F12 parou a execução e o Bridge conseguiu reabrir imediatamente COM8, confirmando liberação pelo Engine. A sessão pessoal do usuário não foi usada no ensaio.

## Histórico da preparação e do adiamento inicial do eco binário

Foi preparado, fora do produto, C:\_Arduino\ScriptPIE_SerialTest\ScriptPIE_SerialTest.ino: LCD e eco de bytes, sem controle de motor. Compilou para arduino:avr:micro: 16866 bytes de flash (58%) e 1016 bytes de RAM (39%).

As tentativas de entrada no bootloader reiniciaram a placa, mas não apresentaram uma porta de bootloader. O usuário decidiu seguir com o firmware atual. A espera de gravação foi cancelada e o LCD continuou mostrando VISION/2; COM8 reapareceu após reconexão. Nenhum gravador ficou aguardando.

O teste manual pie_serial_hardware_tests.exe COM8 foi compilado para o futuro firmware SERIAL_TEST/1. Não foi executado nesta entrega e não participa do total de regressões. Ele prevê eco de 256/4096/65536 bytes, com leituras fragmentadas e verificação exata. O firmware da bancada e seu protocolo não entram na distribuição nem na API serial.

Detalhes do contrato e exemplos: SERIAL_API.md. Evidências de software e teste físico inicial: build/verification.json e build/serial-verification.json.
