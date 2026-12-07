# MAIZO OPL — Supreme Edition

<p align="center">
  <strong>Uma experiência MAIZO para o Open PS2 Loader.</strong><br>
  Interface moderna, biblioteca unificada e recursos extras para transformar o OPL em uma central de jogos e homebrews no PlayStation 2.
</p>

<p align="center">
  <img alt="Version" src="https://img.shields.io/badge/version-0.1-blue">
  <img alt="Platform" src="https://img.shields.io/badge/platform-PlayStation%202-111111">
  <img alt="Language" src="https://img.shields.io/badge/language-C-informational">
  <img alt="Status" src="https://img.shields.io/badge/status-alpha-orange">
</p>

> **MAIZO OPL 0.1 é uma versão inicial/experimental.** Algumas funções dependem da variante de compilação, do dispositivo conectado ou de compatibilidade específica do jogo. Recursos marcados como experimentais ainda precisam de validação em consoles PS2 reais. Não representa uma versão final ou compatibilidade universal.

---

## O que é

O **MAIZO OPL** é uma edição personalizada e em desenvolvimento do [Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader), voltada a uma interface mais moderna e a recursos adicionais de navegação, controles, cheats e experiência durante os jogos.

O projeto preserva a base e os mecanismos do OPL sempre que possível: inicialização dos jogos, módulos de armazenamento, configurações por jogo, VMC, GSM, PadEmu e demais componentes originais compatíveis com cada build.

## Destaques do MAIZO

- **MAIZO Supreme / OLED UI** — interface escura, minimalista, com foco visual azul, ícones próprios e navegação por abas.
- **Biblioteca unificada** — reúne títulos PS2, PS1 e aplicativos em uma navegação central, respeitando a origem de cada item e evitando duplicações.
- **Favoritos persistentes** — marca e remove jogos favoritos, mantendo os dados na configuração do OPL.
- **MAIZO In-Game PRO** — menu experimental dentro do jogo, com controles de imagem e opções de sistema.
- **MAIZO GS Filters** — filtros de saída de imagem baseados nos circuitos do GS, com verificações de compatibilidade e restauração.
- **USB HID expandido** — decodificação experimental de descritores HID para controles USB selecionados, além dos caminhos originais de controle.
- **Twin USB** — suporte experimental ao receptor de dois jogadores 0810:0001, com separação de entradas P1/P2 e diagnóstico.
- **Bluetooth Manager** — fluxo de busca e conexão Bluetooth Classic integrado ao PadEmu, sujeito à compatibilidade do adaptador e do controle.
- **Cheat Database** — leitura de banco ZIP CheatDevice e integração com o mecanismo PS2RD existente.
- **MAIZO Store** — catálogo remoto de homebrews, com validação de integridade dos arquivos antes da instalação.

---

## Funcionalidades

### 1. Interface MAIZO Supreme

- Tema escuro inspirado em OLED, superfícies discretas e realce azul.
- Biblioteca com abas **TODOS, PS2, PS1, APPS, FAVORITOS e CONFIGURAÇÕES**.
- Navegação por controle, capas, título, plataforma e fonte do jogo.
- Ícones MAIZO desenhados para as principais áreas e ações.
- Favoritos persistentes, com identificação estável por plataforma e item.
- Painéis e formulários integrados às configurações reais do OPL.
- Opção para reduzir/desativar animações da interface.
- Cache de capas com limites de memória e tratamento de imagens inválidas.

### 2. Carregamento e armazenamento

O projeto mantém os mecanismos de carregamento do OPL, conforme a configuração e os módulos disponíveis na build:

- **USB** — dispositivos FAT32/exFAT, conforme suporte do módulo e da versão.
- **HDD interno** — unidades conectadas pelo adaptador de expansão.
- **SMB** — carregamento pela rede local.
- **MX4SIO**, **iLink** e demais fontes herdadas do OPL, conforme a build.
- Imagens **ISO**, **ZSO** e formatos legados suportados pelo OPL.
- Aplicativos homebrew em formato **ELF**.
- Configurações individuais, capas, temas, idiomas e arquivos auxiliares.

O suporte efetivo depende do hardware, do sistema de arquivos, da configuração e da variante compilada. Consulte também a documentação original do OPL para a preparação dos dispositivos.

### 3. PS1, POPStarter e aplicativos

- Aba própria para títulos PS1.
- Integração com o fluxo POPStarter existente no OPL.
- Leitura das capas e imagens ART disponíveis.
- Aba APPS para aplicativos ELF reconhecidos pelas fontes configuradas.
- Informações de arquivos externos ausentes ou inválidos quando detectadas.

A execução de PS1 depende dos arquivos POPStarter e dos requisitos de cada título. Arquivos de BIOS, jogos ou dados protegidos não são fornecidos pelo projeto.

### 4. MAIZO In-Game PRO — experimental

Um menu compacto desenhado diretamente no framebuffer do jogo por rotinas de baixo nível do PS2.

**O que oferece nesta fase:**
- Acesso pelo atalho IGR existente do OPL, quando a função está habilitada e as condições técnicas são atendidas.
- Painel compacto de sistema e opções de imagem.
- Ajustes limitados de geometria/display por meio do caminho GSM.
- Opção de restaurar os parâmetros originais observados.
- Retorno ao jogo ou acesso ao fluxo IGR original.

**Limites importantes:**
- Desativado por padrão e opcional nas configurações.
- A implementação atual depende de condições específicas, incluindo GSM ativo e framebuffer reconhecido.
- Alguns jogos, modos de vídeo e caminhos DMA/MFIFO podem ser incompatíveis.
- Nem todas as categorias exibidas representam controles ativos: controles e cheats podem mostrar apenas estado/instruções nesta versão.
- Não há garantia de funcionamento em todos os jogos. Se um título apresentar problemas, desative o recurso para ele ou globalmente.

### 5. MAIZO GS Filters — experimental

Controles de filtros baseados nos registradores e circuitos de saída do Graphics Synthesizer:

- **Original** — restaura a configuração observada do jogo.
- **Smooth / Deflicker** — filtro vertical de duas amostras em condições específicas de entrelaçamento.
- **Sharp** — selecionável apenas quando a composição original do jogo atende aos requisitos do filtro.
- Proteções para modos progressivos, mudanças inesperadas de configuração e troca de framebuffer.
- Filtros iniciam desligados; opções incompatíveis não devem ser forçadas.

AA1, bilinear e dithering continuam sob controle do jogo nesta implementação. Os filtros não são shaders e não aumentam a resolução nativa.

### 6. Controles — PadEmu, USB HID e Bluetooth

- Preservação dos caminhos originais de DualShock 3/4 USB e Bluetooth nas variantes correspondentes.
- Decodificador HID experimental baseado na leitura do descritor USB.
- Mapeamento de eixos, botões, hat switch e direções digitais para a interface DS2 do PadEmu.
- Alvo de testes Microntek/DragonRise **VID:PID 0079:0006**.
- Suporte experimental ao receptor Twin USB **0810:0001**, com relatórios separados para P1 e P2.
- Diagnóstico para identificar etapas de enumeração, interface, endpoint e recepção de pacotes.
- Gerenciador Bluetooth Classic com busca, seleção e tentativa de conexão em adaptadores compatíveis.

**Atenção:** VID/PID iguais não garantem descritores ou firmwares iguais. Nem todos os controles genéricos, clones DS4, adaptadores ou protocolos de vibração são suportados. A compatibilidade deve ser confirmada no console e no jogo utilizado.

### 7. Cheats e Cheat Database

- Mantém o mecanismo PS2RD e os arquivos CHT tradicionais do OPL.
- Leitura de banco CheatDevice em ZIP, incluindo entradas TXT/CHT compatíveis.
- Busca por ID do jogo e verificação de integridade CRC.
- Tratamento de entradas ambíguas para evitar seleção automática de códigos de outra versão.
- Seleção manual de grupos e gravação das escolhas por jogo.
- Busca do arquivo em dispositivos e fontes configuradas, incluindo o caminho:
  `/Cheats/CheatDatabase.zip`.

Nem todos os formatos, códigos criptografados ou recursos exclusivos de outros engines são compatíveis. O banco não substitui o motor PS2RD.

### 8. MAIZO Store

- Catálogo remoto de homebrews.
- Navegação e instalação pela interface do OPL.
- Download por HTTPS/TLS nas condições suportadas pelo PS2.
- Verificação de tamanho e SHA-256 contra valores aprovados na build.
- Arquivos instalados na estrutura APPS do dispositivo.
- Créditos, autores e licenças associados aos itens do catálogo.

A loja não distribui jogos comerciais, BIOS ou dados protegidos. Alguns homebrews exigem arquivos adicionais obtidos legalmente pelo próprio usuário. A conexão depende de Ethernet, DNS, relógio e certificados válidos.

---

## Estado dos recursos

| Recurso | Situação nesta versão |
| --- | --- |
| Base de carregamento OPL | Herdada do OPL; depende da configuração |
| Interface MAIZO Supreme/OLED | Implementada; validação de hardware pendente |
| Biblioteca unificada e favoritos | Implementados |
| USB / HDD / SMB / MX4SIO / iLink | Recursos herdados; conforme módulos e hardware |
| PS1 / POPStarter / APPS | Integração com os fluxos existentes |
| PadEmu DS3/DS4 | Conforme variante e dispositivo |
| USB HID Microntek / Twin | Experimental |
| Gerenciador Bluetooth Classic | Experimental |
| Cheat Database ZIP | Implementado com limites de formato |
| MAIZO Store | Implementação integrada; requer teste de rede real |
| In-Game PRO | Experimental, opcional e condicionado |
| MAIZO GS Filters | Experimental e condicionado |

## Instalação e uso

1. Baixe um ELF disponibilizado na seção de versões ou nos artefatos de CI, quando houver.
2. Mantenha uma cópia da versão funcional do OPL antes de testar uma build experimental.
3. Copie o ELF para o dispositivo usado pelo seu método de inicialização.
4. Inicie o OPL pelo método habitual do seu console.
5. Configure os dispositivos e fontes de jogos nas configurações.
6. Ative recursos experimentais individualmente e teste primeiro com jogos que possam ser reiniciados sem risco aos dados.

**Não substitua seu único carregador funcional por uma build experimental.** Faça backup das configurações e dos cartões de memória virtuais antes dos testes.

## Compilação

O projeto utiliza o toolchain do **PS2SDK** e as dependências do OPL.

Em um ambiente com PS2SDK configurado:

```sh
git clone https://github.com/maizon/MaizoOPL.git
cd MaizoOPL
make
```

As opções de compilação e variantes devem seguir o `Makefile` e os workflows em `.github/workflows/`. Recursos como PadEmu/IGS podem variar conforme as flags usadas. Uma compilação bem-sucedida não substitui testes de execução no PS2 real.

## Documentação técnica

- [MAIZO OLED / Supreme UI](docs/MAIZO_OLED.md)
- [MAIZO In-Game PRO](docs/MAIZO_INGAME_PRO.md)
- [USB HID e Bluetooth](docs/MAIZO_USBHID.md)
- [Cheat Database](docs/MAIZO_CHEAT_DATABASE.md)
- [MAIZO Store](docs/MAIZO_STORE.md)
- [CHANGELOG](CHANGELOG)
- [Créditos](CREDITS)
- [Licença](LICENSE)

## Roadmap

- Ampliar a validação em PS2 FAT e Slim reais.
- Aumentar a compatibilidade do In-Game PRO sem comprometer o carregamento e a execução dos jogos.
- Melhorar a independência entre entrada do menu OPL e entrada de jogo.
- Testar mais descritores USB HID, receptores Twin e controles Bluetooth.
- Validar a interface, capas, overscan e modos de vídeo em CRT e telas modernas.
- Consolidar os resultados de CI e os testes físicos antes de declarar recursos estáveis.

## Créditos e licença

MAIZO OPL é baseado no **Open PS2 Loader** e preserva os créditos dos autores e contribuidores originais. Consulte [CREDITS](CREDITS) e [LICENSE](LICENSE) para os avisos completos.

Os componentes e bibliotecas de terceiros mantêm suas respectivas licenças. MAIZO não reivindica autoria sobre o trabalho original do OPL ou de projetos externos utilizados como referência.

---

<p align="center">
  <strong>MAIZO OPL 0.1</strong><br>
  Feito para expandir a experiência do PlayStation 2, sem esquecer os limites reais do hardware.
</p>
