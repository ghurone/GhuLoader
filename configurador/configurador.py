"""configurador.py - prepara o cartao do Mega Drive no PC (GhuLoader.pyw abre).

Tres colunas: pastas, jogos (com busca) e o jogo escolhido. O cabecalho do
jogo mostra o que o lancador mostra: nome, bandeira, ano e disquete.
Abas: Imagem (capa, telas ou do PC, com previa de como fica no console, e
a versao do jogo no libretro escolhida a mao), Cheats (ligar, novo, editar,
remover, buscar no libretro), Save (patch, exportar, importar e apagar o
save), Opcoes (as do botao C no console) e Cartucho (informacoes, bandeira,
renomear, remover). Adiciona jogos e prepara pastas numa fila, varios
jogos ao mesmo tempo em processos separados. A janela Saves lista todos os
saves do cartao. Leitura e rede rodam fora da janela.
Roda no Windows, Mac e Linux (Python 3 com Tkinter e Pillow).

Uso: python configurador.py [E:/]
"""
import multiprocessing
import os
import queue
import re
import sys
import tkinter as tk
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from concurrent.futures.process import BrokenProcessPool
from tkinter import filedialog, messagebox, simpledialog, ttk

from PIL import Image, ImageTk

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cap  # noqa: E402
import cartao as ct  # noqa: E402
import rksaves  # noqa: E402

# tema Caixa, o mesmo do lancador
FUNDO = '#DBDBDB'
SUPERFICIE = '#EDEDED'
LINHA = '#B6B6B6'
PRETO = '#000000'
CINZA = '#494949'
VERMELHO = '#DB2400'
FONTE = FONTE_PEQUENA = FONTE_TITULO = FONTE_JOGO = None     # definidas em fontes()
LARANJA = '#A04E00'
LENDO = ('…', '', '', '', None)     # resumo de um jogo que ainda esta sendo lido
# o que se sabe do jogo neste console (compatibilidade.py): cor na lista e no painel
COR_COMPAT = {ct.compat.NAO_RODA: VERMELHO, ct.compat.TALVEZ: LARANJA, ct.compat.LIMITE: CINZA}


def fontes(raiz):
    """a fonte padrao do sistema em cada tamanho: funciona no Windows, Mac e Linux"""
    global FONTE, FONTE_PEQUENA, FONTE_TITULO, FONTE_JOGO
    from tkinter import font
    familia = font.nametofont('TkDefaultFont', root=raiz).actual('family')
    FONTE = (familia, 10)
    FONTE_PEQUENA = (familia, 9)
    FONTE_TITULO = (familia, 11, 'bold')
    FONTE_JOGO = (familia, 17, 'bold')


# -- desenhos pequenos do lancador (bandeiras e disquete), dobrados
DISQUETE = ('#######.' '#.....##' '#.....##' '########'
            '########' '##....##' '##.##.##' '########')


def imagem_bandeira(b, escala=2):
    d = ct.desenhos_bandeiras()[b]
    img = Image.new('RGB', (13, 9), (73, 73, 73))
    for k, ch in enumerate(d):
        img.putpixel((1 + k % 11, 1 + k // 11), ct.CORES_BANDEIRA[ch])
    return img.resize((13 * escala, 9 * escala), Image.NEAREST)


def imagem_disquete(escala=2):
    img = Image.new('RGBA', (8, 8), (0, 0, 0, 0))
    for k, ch in enumerate(DISQUETE):
        if ch == '#':
            img.putpixel((k % 8, k // 8), (219, 36, 0, 255))
    return img.resize((8 * escala, 8 * escala), Image.NEAREST)


def centralizar(top, pai):
    """poe a janela no meio da janela de quem a abriu"""
    top.update_idletasks()
    w, h = top.winfo_width(), top.winfo_height()
    x = pai.winfo_rootx() + (pai.winfo_width() - w) // 2
    y = pai.winfo_rooty() + (pai.winfo_height() - h) // 3
    top.geometry('+%d+%d' % (max(x, 0), max(y, 0)))


def legivel(nome_libretro):
    """o libretro troca & por _ nos nomes de arquivo"""
    return nome_libretro.replace(' _ ', ' & ')


def tamanho(n):
    return '%d KB' % (n // 1024) if n >= 1024 and n % 1024 == 0 else '%d bytes' % n


def resultado(f, volta):
    """(volta, resultado, erro) de um trabalho que terminou; cancelado nao volta"""
    if f.cancelled():
        return None, None, None
    e = f.exception()
    return volta, None if e else f.result(), e


def com_rolagem(quadro, lista):
    """lista com barra vertical; a barra entra primeiro para nao ser cortada
    quando a coluna fica estreita"""
    rolar = ttk.Scrollbar(quadro, orient='vertical', command=lista.yview)
    lista.configure(yscrollcommand=rolar.set)
    rolar.pack(side='right', fill='y')
    lista.pack(side='left', fill='both', expand=True)


class Dica:
    """texto que aparece quando o mouse para em cima do widget"""

    def __init__(self, widget, texto):
        self.widget, self.texto, self.janela, self.espera = widget, texto, None, None
        widget.bind('<Enter>', self.agendar, add='+')
        widget.bind('<Leave>', self.fechar, add='+')

    def agendar(self, _=None):
        self.espera = self.widget.after(500, self.abrir)

    def abrir(self):
        texto = self.texto() if callable(self.texto) else self.texto
        if not texto:
            return
        self.janela = tk.Toplevel(self.widget)
        self.janela.overrideredirect(True)
        tk.Label(self.janela, text=texto, bg='#FFFFFF', fg=PRETO, font=FONTE_PEQUENA, padx=6, pady=3,
                 relief='solid', bd=1).pack()
        self.janela.geometry('+%d+%d' % (self.widget.winfo_rootx(),
                                         self.widget.winfo_rooty() + self.widget.winfo_height() + 4))

    def fechar(self, _=None):
        if self.espera:
            self.widget.after_cancel(self.espera)
            self.espera = None
        if self.janela:
            self.janela.destroy()
            self.janela = None


# -- janela
class Janela:
    def __init__(self, raiz):
        self.tk = tk.Tk()
        self.tk.title('GhuLoader')
        self.tk.geometry('1240x760')
        self.tk.minsize(1000, 620)
        self.tk.configure(bg=FUNDO)
        icone = os.path.join(ct.DADOS, 'assets', 'icone.png')
        if os.path.exists(icone):
            self.icone = tk.PhotoImage(file=icone)
            self.tk.iconphoto(True, self.icone)
        self.cartao = None
        self.pasta = None
        self.jogo = None
        self.janela_saves = None
        self.fotos = {}
        self.resumos = {}       # (pasta, arquivo) -> (imagem, cheats, save) da lista
        self.lendo = set()
        fontes(self.tk)
        self.fila = queue.Queue()
        self.rapidos = ThreadPoolExecutor(max_workers=4)
        self.preparo = Preparo(self)
        self.estilo()
        self.montar()
        self.tk.protocol('WM_DELETE_WINDOW', self.fechar)
        self.tk.after(50, self.receber)
        self.tk.after(60, self.dividir)
        if raiz:
            self.abrir_cartao(raiz)
        else:
            self.vazio('Encaixe o cartão do Mega Drive no PC e clique em Trocar cartão.')

    def dividir(self):
        """pastas estreitas, painel do jogo com espaco para as duas previas"""
        self.tk.update_idletasks()
        largura = self.corpo.winfo_width()
        self.corpo.sashpos(0, 200)
        self.corpo.sashpos(1, max(largura - 560, 520))

    # leitura e rede fora da janela; o resultado volta pela fila
    def tarefa(self, funcao, args, volta=None):
        f = self.rapidos.submit(funcao, *args)
        f.add_done_callback(lambda f: self.fila.put(resultado(f, volta)))

    def receber(self):
        try:
            while True:
                volta, r, erro = self.fila.get_nowait()
                if erro:
                    self.aviso('Não deu certo: %s' % ct.motivo(erro))
                elif volta:
                    volta(r)
        except queue.Empty:
            pass
        self.tk.after(50, self.receber)

    def na_janela(self, funcao):
        """chama funcao() na janela, vindo de outra thread"""
        self.fila.put((lambda _: funcao(), None, None))

    def fechar(self):
        self.preparo.encerrar()
        self.rapidos.shutdown(wait=False, cancel_futures=True)
        self.tk.destroy()

    def aviso(self, texto):
        self.var_status.set(texto)

    # aparencia
    def estilo(self):
        e = ttk.Style(self.tk)
        e.theme_use('clam')
        e.configure('.', background=FUNDO, foreground=PRETO, font=FONTE, bordercolor=LINHA)
        e.configure('TFrame', background=FUNDO)
        e.configure('Superficie.TFrame', background=SUPERFICIE)
        e.configure('TLabel', background=FUNDO)
        e.configure('Superficie.TLabel', background=SUPERFICIE)
        e.configure('Fraco.TLabel', foreground=CINZA, font=FONTE_PEQUENA)
        e.configure('Secao.TLabel', font=FONTE_TITULO)
        e.configure('TButton', background='#FAFAFA', padding=(12, 5), relief='solid', borderwidth=1,
                    bordercolor='#9A9A9A', lightcolor='#FAFAFA', darkcolor='#FAFAFA',
                    focusthickness=1, focuscolor=PRETO)
        e.map('TButton', background=[('active', '#FFFFFF'), ('disabled', SUPERFICIE)],
              foreground=[('disabled', LINHA)], bordercolor=[('active', PRETO)])
        e.configure('Principal.TButton', background=VERMELHO, foreground='#FFFFFF',
                    bordercolor=VERMELHO, lightcolor=VERMELHO, darkcolor=VERMELHO,
                    font=FONTE_TITULO)
        e.map('Principal.TButton', background=[('active', '#B51E00')])
        e.configure('Rodape.TButton', padding=(10, 0), font=FONTE_PEQUENA)
        e.configure('Treeview', background=SUPERFICIE, fieldbackground=SUPERFICIE, rowheight=24,
                    bordercolor=LINHA, font=FONTE)
        e.map('Treeview', background=[('selected', PRETO)], foreground=[('selected', '#FFFFFF')])
        e.configure('Treeview.Heading', background=FUNDO, foreground=CINZA, font=FONTE_PEQUENA,
                    relief='flat', bordercolor=LINHA)
        e.configure('TNotebook', background=FUNDO, borderwidth=0, tabmargins=(0, 6, 0, 0))
        e.configure('TNotebook.Tab', background=FUNDO, foreground=CINZA, padding=(16, 6),
                    font=FONTE, bordercolor=LINHA)
        e.map('TNotebook.Tab', background=[('selected', SUPERFICIE)],
              foreground=[('selected', PRETO)])
        e.configure('TRadiobutton', background=SUPERFICIE)
        e.configure('Opcao.TRadiobutton', background=SUPERFICIE, padding=(2, 3))
        e.configure('Opcao.TCheckbutton', background=SUPERFICIE, padding=(2, 3))
        e.configure('TEntry', fieldbackground='#FFFFFF', bordercolor=LINHA, padding=4)
        e.configure('TCombobox', fieldbackground='#FFFFFF', padding=3)
        e.configure('Horizontal.TProgressbar', background=VERMELHO, troughcolor=SUPERFICIE,
                    bordercolor=LINHA)

    def montar(self):
        # cartao: o que vale para ele inteiro
        barra = ttk.Frame(self.tk, padding=(12, 10, 12, 8))
        barra.pack(fill='x')
        self.var_raiz = tk.StringVar(value='Nenhum cartão')
        rotulo = ttk.Label(barra, textvariable=self.var_raiz, style='Secao.TLabel')
        rotulo.pack(side='left')
        Dica(rotulo, lambda: self.cartao and os.path.normpath(self.cartao.raiz))
        ttk.Button(barra, text='Trocar cartão…', command=self.escolher_cartao).pack(side='left', padx=8)
        ttk.Button(barra, text='Boot loader…', command=self.boot_loader).pack(side='right')
        ttk.Button(barra, text='Saves…', command=self.abrir_saves).pack(side='right', padx=8)
        bt = ttk.Button(barra, text='Preparar todas as pastas', command=self.preparar_tudo)
        bt.pack(side='right')
        Dica(bt, 'Gera imagem, cheats e patch de save de todos os jogos do cartão, uma pasta depois da outra')

        corpo = ttk.PanedWindow(self.tk, orient='horizontal')
        corpo.pack(fill='both', expand=True, padx=12)
        self.corpo = corpo

        col_pastas = ttk.Frame(corpo)
        corpo.add(col_pastas, weight=0)
        ttk.Label(col_pastas, text='Pastas', style='Fraco.TLabel').pack(anchor='w', pady=(0, 2))
        ttk.Button(col_pastas, text='Nova pasta…', command=self.nova_pasta).pack(side='bottom', anchor='w',
                                                                               pady=(8, 0))
        quadro = ttk.Frame(col_pastas)
        quadro.pack(fill='both', expand=True)
        self.lista_pastas = tk.Listbox(quadro, width=24, exportselection=False, activestyle='none',
                                       bg=SUPERFICIE, fg=PRETO, selectbackground=PRETO,
                                       selectforeground='#FFFFFF', relief='flat', highlightthickness=1,
                                       highlightbackground=LINHA, highlightcolor=PRETO, font=FONTE)
        com_rolagem(quadro, self.lista_pastas)
        self.lista_pastas.bind('<<ListboxSelect>>', self.mudou_pasta)

        col_jogos = ttk.Frame(corpo, padding=(10, 0, 0, 0))
        corpo.add(col_jogos, weight=1)
        self.var_busca = tk.StringVar()
        self.busca_campo = ttk.Entry(col_jogos, textvariable=self.var_busca)
        self.busca_campo.pack(fill='x', pady=(0, 6))
        self.texto_guia(self.busca_campo, 'Buscar jogo nesta pasta (Ctrl+F)')
        botoes = ttk.Frame(col_jogos)
        botoes.pack(side='bottom', fill='x', pady=(8, 0))
        ttk.Button(botoes, text='Adicionar jogos…', style='Principal.TButton',
                   command=self.adicionar_jogos).pack(side='left')
        bt = ttk.Button(botoes, text='Preparar a pasta', command=self.preparar_pasta)
        bt.pack(side='left', padx=8)
        Dica(bt, 'Refaz imagem, cheats e patch de save de todos os jogos da pasta')
        quadro = ttk.Frame(col_jogos)
        quadro.pack(fill='both', expand=True)
        self.arvore = ttk.Treeview(quadro, columns=('nome', 'imagem', 'cheats', 'save', 'patch'),
                                   show='headings', selectmode='browse')
        for col, nome, larg in (('nome', 'Jogo', 230), ('imagem', 'Imagem', 92),
                                ('cheats', 'Cheats', 64), ('save', 'Save', 62), ('patch', 'Patch', 50)):
            self.arvore.heading(col, text=nome, anchor='w')
            self.arvore.column(col, width=larg, minwidth=40, anchor='w', stretch=col == 'nome')
        for nivel in (ct.compat.NAO_RODA, ct.compat.TALVEZ):
            self.arvore.tag_configure(nivel, foreground=COR_COMPAT[nivel])
        com_rolagem(quadro, self.arvore)
        self.arvore.bind('<<TreeviewSelect>>', self.mudou_jogo)
        self.var_busca.trace_add('write', lambda *_: self.encher_jogos())
        self.tk.bind('<Control-f>', lambda _: self.focar_busca())

        self.painel = ttk.Frame(corpo, padding=(14, 0, 0, 0))
        corpo.add(self.painel, weight=0)
        self.montar_painel()

        rodape = ttk.Frame(self.tk, padding=(12, 6))
        rodape.pack(fill='x')
        ttk.Frame(rodape, width=1, height=24).pack(side='left')     # a altura da fila, para nao pular
        # a fila de preparo: so aparece enquanto tem jogo nela
        self.quadro_fila = ttk.Frame(rodape)
        self.var_fila = tk.StringVar()
        ttk.Label(self.quadro_fila, textvariable=self.var_fila, style='Fraco.TLabel').pack(side='left')
        self.progresso = ttk.Progressbar(self.quadro_fila, length=180)
        self.progresso.pack(side='left', padx=8)
        bt = ttk.Button(self.quadro_fila, text='Parar', style='Rodape.TButton', command=self.preparo.parar)
        bt.pack(side='left')
        Dica(bt, 'Tira da fila os jogos que ainda não começaram')
        self.var_status = tk.StringVar()
        self.lbl_status = ttk.Label(rodape, textvariable=self.var_status, style='Fraco.TLabel')
        self.lbl_status.pack(side='left')

    def texto_guia(self, entrada, texto):
        """texto cinza dentro do campo enquanto ele esta vazio"""
        var = entrada.cget('textvariable')

        def mostrar(_=None):
            if not self.tk.globalgetvar(var):
                entrada.configure(foreground=CINZA)
                entrada.insert(0, texto)
                entrada.guia = True

        def tirar(_=None):
            if getattr(entrada, 'guia', False):
                entrada.guia = False
                entrada.delete(0, 'end')
                entrada.configure(foreground=PRETO)
        entrada.bind('<FocusIn>', tirar)
        entrada.bind('<FocusOut>', mostrar)
        mostrar()

    def busca(self):
        if getattr(self.busca_campo, 'guia', False):
            return ''
        return self.var_busca.get().strip().lower()

    def focar_busca(self):
        self.busca_campo.focus_set()
        self.busca_campo.select_range(0, 'end')

    # -- painel do jogo
    def montar_painel(self):
        cab = ttk.Frame(self.painel)
        cab.pack(fill='x')
        self.var_titulo = tk.StringVar()
        self.lbl_titulo = ttk.Label(cab, textvariable=self.var_titulo, font=FONTE_JOGO,
                                    wraplength=520, justify='left')
        self.lbl_titulo.pack(anchor='w')
        self.linha_info = ttk.Frame(cab)
        self.linha_info.pack(anchor='w', pady=(2, 0))
        # o que se sabe do jogo neste console: so aparece quando ha algo a dizer
        self.lbl_compat = ttk.Label(cab, wraplength=520, justify='left')
        self.abas = ttk.Notebook(self.painel)
        self.abas.pack(fill='both', expand=True, pady=(4, 0))
        self.aba_imagem = ttk.Frame(self.abas, style='Superficie.TFrame', padding=14)
        self.aba_cheats = ttk.Frame(self.abas, style='Superficie.TFrame', padding=14)
        self.aba_save = ttk.Frame(self.abas, style='Superficie.TFrame', padding=14)
        self.aba_opcoes = ttk.Frame(self.abas, style='Superficie.TFrame', padding=14)
        self.aba_cartucho = ttk.Frame(self.abas, style='Superficie.TFrame', padding=14)
        for aba, nome in ((self.aba_imagem, 'Imagem'), (self.aba_cheats, 'Cheats'),
                          (self.aba_save, 'Save'), (self.aba_opcoes, 'Opções'),
                          (self.aba_cartucho, 'Cartucho')):
            self.abas.add(aba, text=nome)
        self.montar_imagem()
        self.montar_cheats()
        self.montar_save()
        self.montar_opcoes()
        self.montar_cartucho()

    def vazio(self, texto):
        self.jogo = None
        self.var_titulo.set(texto)
        self.lbl_titulo.configure(font=FONTE, foreground=CINZA)
        for w in self.linha_info.winfo_children():
            w.destroy()
        self.lbl_compat.pack_forget()
        self.abas.pack_forget()

    def mostrar_painel(self):
        if not self.abas.winfo_ismapped():
            self.abas.pack(fill='both', expand=True, pady=(4, 0))

    # aba Imagem
    def montar_imagem(self):
        a = self.aba_imagem
        self.var_tipo = tk.StringVar(value='padrao')
        opcoes = ttk.Frame(a, style='Superficie.TFrame')
        opcoes.pack(fill='x')
        for i, (v, n) in enumerate(ct.TIPOS_IMAGEM):
            ttk.Radiobutton(opcoes, text=n, value=v, variable=self.var_tipo, style='Opcao.TRadiobutton',
                            command=self.mudou_tipo).grid(row=i // 3, column=i % 3, sticky='w', padx=(0, 14))
        # de onde vem a imagem: muda com a escolha acima
        self.linha_fonte = ttk.Frame(a, style='Superficie.TFrame')
        self.linha_fonte.pack(fill='x', pady=(10, 0))
        self.btn_fonte = ttk.Button(self.linha_fonte, command=self.escolher_libretro)
        self.var_fonte = tk.StringVar()
        ttk.Label(self.linha_fonte, textvariable=self.var_fonte, style='Superficie.TLabel', wraplength=340,
                  justify='left').pack(side='left')
        quadros = ttk.Frame(a, style='Superficie.TFrame')
        quadros.pack(anchor='w', pady=12)
        self.tela_original = self.quadro_previa(quadros, 'Imagem original', 0)
        self.tela_console = self.quadro_previa(quadros, 'No Mega Drive', 1)
        padrao = ttk.Frame(a, style='Superficie.TFrame')
        padrao.pack(fill='x', side='bottom')
        ttk.Label(padrao, text='Padrão do cartão', style='Superficie.TLabel').pack(side='left')
        self.var_padrao = tk.StringVar()
        caixa = ttk.Combobox(padrao, textvariable=self.var_padrao, state='readonly', width=14,
                             values=[n for _, n in ct.PADROES])
        caixa.pack(side='left', padx=8)
        caixa.bind('<<ComboboxSelected>>', self.mudou_padrao)
        ttk.Label(padrao, text='Os jogos em "Padrão do cartão" usam este tipo.', style='Fraco.TLabel',
                  background=SUPERFICIE).pack(side='left')

    def quadro_previa(self, pai, titulo, col):
        f = ttk.Frame(pai, style='Superficie.TFrame')
        f.grid(row=0, column=col, padx=(0, 16), sticky='n')
        ttk.Label(f, text=titulo, style='Fraco.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(0, 2))
        tela = tk.Canvas(f, width=208, height=288, bg=FUNDO, highlightthickness=0)
        tela.pack()
        return tela

    def desenhar(self, tela, img, texto='Sem imagem'):
        """a imagem no meio do quadro: capa em pe e tela deitada ficam centradas"""
        tela.delete('all')
        self.fotos.pop(tela, None)
        w, h = int(tela.cget('width')), int(tela.cget('height'))
        if img is None:
            tela.create_text(w // 2, h // 2, text=texto, fill=CINZA, font=FONTE_PEQUENA)
            return
        img = img.copy()
        img.thumbnail((w, h))
        foto = ImageTk.PhotoImage(img)
        self.fotos[tela] = foto
        tela.create_image(w // 2, h // 2, image=foto, anchor='center')

    # aba Cheats
    def montar_cheats(self):
        a = self.aba_cheats
        topo = ttk.Frame(a, style='Superficie.TFrame')
        topo.pack(fill='x')
        ttk.Label(topo, text='Dois cliques (ou a barra de espaço) ligam e desligam o cheat.',
                  style='Fraco.TLabel', background=SUPERFICIE).pack(side='left')
        quadro = ttk.Frame(a, style='Superficie.TFrame')
        quadro.pack(fill='both', expand=True, pady=8)
        self.lista_cheats = ttk.Treeview(quadro, columns=('codigos',), selectmode='browse', height=12)
        self.lista_cheats.heading('#0', text='Cheat', anchor='w')
        self.lista_cheats.heading('codigos', text='Códigos', anchor='w')
        self.lista_cheats.column('#0', width=300, stretch=True)
        self.lista_cheats.column('codigos', width=130, stretch=False)
        self.lista_cheats.tag_configure('ligado', foreground=VERMELHO)
        self.lista_cheats.tag_configure('grupo', font=FONTE_TITULO)
        self.lista_cheats.tag_configure('vazio', foreground=CINZA)
        com_rolagem(quadro, self.lista_cheats)
        self.lista_cheats.bind('<Double-1>', lambda _: self.trocar_cheat())
        self.lista_cheats.bind('<space>', lambda _: self.trocar_cheat())
        self.lista_cheats.bind('<Delete>', lambda _: self.remover_cheat())
        self.lista_cheats.bind('<<TreeviewSelect>>', lambda _: self.cheat_mudou())
        botoes = ttk.Frame(a, style='Superficie.TFrame')
        botoes.pack(fill='x')
        ttk.Button(botoes, text='Novo cheat…', command=lambda: self.editar_cheat(None)).pack(side='left')
        self.btn_editar_cheat = ttk.Button(botoes, text='Editar…', command=self.editar_selecionado)
        self.btn_editar_cheat.pack(side='left', padx=6)
        self.btn_remover_cheat = ttk.Button(botoes, text='Remover…', command=self.remover_cheat)
        self.btn_remover_cheat.pack(side='left')
        bt = ttk.Button(botoes, text='Buscar no libretro', command=self.buscar_cheats)
        bt.pack(side='right')
        Dica(bt, 'Baixa de novo a lista do libretro. Os cheats que você criou ficam.')
        self.cheats = []

    # aba Save
    def montar_save(self):
        a = self.aba_save
        self.lbl_sem_save = ttk.Label(a, text='Este jogo não salva progresso.', style='Superficie.TLabel')
        self.quadro_save = ttk.Frame(a, style='Superficie.TFrame')
        a = self.quadro_save
        ttk.Label(a, text='Gravar no cartão', style='Secao.TLabel', background=SUPERFICIE).pack(anchor='w')
        self.var_save_det = tk.StringVar()
        ttk.Label(a, textvariable=self.var_save_det, style='Superficie.TLabel', wraplength=440,
                  justify='left').pack(anchor='w', pady=(4, 8))
        ttk.Button(a, text='Gerar o patch de save', command=self.gerar_patch).pack(anchor='w')
        ttk.Label(a, text='O patch faz o jogo gravar no cartão na hora em que ele salva.',
                  style='Fraco.TLabel', background=SUPERFICIE, wraplength=440,
                  justify='left').pack(anchor='w', pady=(6, 0))

        ttk.Label(a, text='Save no cartão', style='Secao.TLabel',
                  background=SUPERFICIE).pack(anchor='w', pady=(24, 4))
        self.var_progresso = tk.StringVar()
        ttk.Label(a, textvariable=self.var_progresso, style='Superficie.TLabel', wraplength=440,
                  justify='left').pack(anchor='w')
        linha = ttk.Frame(a, style='Superficie.TFrame')
        linha.pack(anchor='w', pady=8)
        self.btn_exportar = ttk.Button(linha, text='Exportar…', command=self.exportar_save)
        self.btn_exportar.pack(side='left')
        self.btn_importar = ttk.Button(linha, text='Importar…', command=self.importar_save)
        self.btn_importar.pack(side='left', padx=6)
        self.btn_apagar_save = ttk.Button(linha, text='Apagar…', command=self.apagar_save)
        self.btn_apagar_save.pack(side='left')
        ttk.Label(a, text='Exportar grava o save num arquivo .srm, que emuladores como o RetroArch '
                          'abrem. Importar traz um save de emulador para o cartão.',
                  style='Fraco.TLabel', background=SUPERFICIE, wraplength=440,
                  justify='left').pack(anchor='w')

    # aba Opções: as do botão C no console
    def montar_opcoes(self):
        a = self.aba_opcoes
        ttk.Label(a, text='As mesmas opções do botão C no console. Mudou aqui, vale na próxima vez que o '
                          'jogo abrir.', style='Fraco.TLabel', background=SUPERFICIE, wraplength=440,
                  justify='left').pack(anchor='w')
        ttk.Label(a, text='Região', style='Secao.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(14, 2))
        self.var_regiao = tk.IntVar()
        self.radios_regiao = []
        for v, nome in enumerate(('Automática', 'Japão', 'Américas', 'Europa')):
            r = ttk.Radiobutton(a, text=nome, value=v, variable=self.var_regiao, style='Opcao.TRadiobutton',
                                command=self.mudou_opcoes)
            r.pack(anchor='w')
            self.radios_regiao.append(r)
        self.var_regiao_det = tk.StringVar()
        ttk.Label(a, textvariable=self.var_regiao_det, style='Fraco.TLabel',
                  background=SUPERFICIE).pack(anchor='w', pady=(2, 0))
        ttk.Label(a, text='Save', style='Secao.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(14, 2))
        self.var_com_save = tk.IntVar()
        self.chk_save = ttk.Checkbutton(a, text='Gravar no cartão sempre que o jogo salvar',
                                        variable=self.var_com_save, style='Opcao.TCheckbutton',
                                        command=self.mudou_opcoes)
        self.chk_save.pack(anchor='w')

        ttk.Label(a, text='Avançado', style='Secao.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(14, 2))
        ttk.Label(a, text='Os clocks que o Neto mudava em alguns jogos. Mexa se o jogo estiver lento, '
                          'acelerado ou com a voz fora do ritmo. A porcentagem é em relação a um Mega Drive.',
                  style='Fraco.TLabel', background=SUPERFICIE, wraplength=440, justify='left').pack(anchor='w')
        grade = ttk.Frame(a, style='Superficie.TFrame')
        grade.pack(anchor='w', pady=(6, 0))
        notas_68k = {rksaves.PASSO_FIEL: ', igual ao Mega Drive', 0: ', o padrão do Neto', 8: ', o padrão da Tectoy'}
        notas_z80 = {rksaves.PASSO_FIEL: ', igual ao Mega Drive', 6: ', o padrão da Tectoy e do Neto',
                     rksaves.Z80_ULTIMO: ', o mais lento do Neto'}
        caixas = []
        for i, (rotulo, valores) in enumerate((
                ('68000', ['%d%%  (%s)%s' % (rksaves.pct_68k(p), rksaves.mhz_68k(p), notas_68k.get(p, ''))
                           for p in range(10)]),
                ('Z80', ['%d%%  (%s)%s' % (rksaves.pct_z80(p), rksaves.mhz_z80(p), notas_z80.get(p, ''))
                         for p in range(rksaves.Z80_ULTIMO + 1)]),
                ('Timers do YM', []))):
            ttk.Label(grade, text=rotulo, style='Superficie.TLabel').grid(row=i, column=0, sticky='w', pady=2)
            caixa = ttk.Combobox(grade, state='readonly', width=40, values=valores)
            caixa.grid(row=i, column=1, sticky='w', padx=(12, 0), pady=2)
            caixa.bind('<<ComboboxSelected>>', lambda _: self.mudou_opcoes())
            caixas.append(caixa)
        self.caixa_68k, self.caixa_z80, self.caixa_ym = caixas
        ttk.Button(a, text='Voltar ao padrão', command=self.opcoes_padrao).pack(anchor='w', side='bottom')

    def opcoes_padrao(self):
        self.var_regiao.set(0)
        self.var_com_save.set(1)
        self.caixa_68k.current(rksaves.PASSO_FIEL)
        self.caixa_z80.current(rksaves.PASSO_FIEL)
        self.caixa_ym.current(0)
        self.mudou_opcoes()

    def mostrar_opcoes(self):
        cab = ct.cabecalho(self.cartao.rom(self.pasta, self.jogo))
        try:
            op = self.cartao.opcoes(self.pasta, self.jogo)
        except OSError:
            op = 0
        self.var_regiao.set(op & rksaves.OP_REGIAO)
        self.var_com_save.set(0 if op & rksaves.OP_SEM_SAVE else 1)
        cartucho = rksaves.REGIOES[rksaves.regiao_cartucho(cab)]
        self.radios_regiao[0].configure(text='Automática (no cartucho: %s)' % cartucho)
        self.chk_save.state(['!disabled' if rksaves.sram(cab) else 'disabled'])
        self.explicar_regiao(cab)
        self.caixa_68k.current(rksaves.passo_68k(op))
        self.caixa_z80.current(rksaves.passo_z80(op))
        # o automatico do YM e o da lista de jogos com voz, ou o $1F
        self.ym_auto = ct.fm_do_jogo(cab) & 0xFF
        self.caixa_ym['values'] = [
            'Automático: %d%%  (valor %04X%s)' % (rksaves.pct_ym(self.ym_auto), 0x2600 | self.ym_auto,
                                                 ', acerto de voz' if self.ym_auto != 0x1F else '')] + \
            ['%d%%  (valor %04X)' % (rksaves.pct_ym(t), 0x2600 | t)
             for t in range(rksaves.YM_MIN, rksaves.YM_MAX + 1)]
        t = rksaves.timer_ym(op)
        self.caixa_ym.current(t - rksaves.YM_MIN + 1 if rksaves.YM_MIN <= t <= rksaves.YM_MAX else 0)

    def clocks_escolhidos(self, op):
        i = self.caixa_ym.current()
        t = rksaves.YM_MIN + i - 1 if i > 0 else 0
        if t == self.ym_auto:
            t = 0
        return rksaves.com_clocks(op, self.caixa_68k.current(), self.caixa_z80.current(), t)

    def explicar_regiao(self, cab):
        efetiva = self.var_regiao.get() or rksaves.regiao_cartucho(cab)
        self.var_regiao_det.set('Europa roda a 50 Hz.' if efetiva == 3 else 'Roda a 60 Hz.')

    def mudou_opcoes(self):
        pasta, jogo = self.pasta, self.jogo
        op = self.clocks_escolhidos(self.var_regiao.get() |
                                    (0 if self.var_com_save.get() else rksaves.OP_SEM_SAVE))
        try:
            self.cartao.gravar_opcoes(pasta, jogo, op)
        except (OSError, ValueError) as e:
            self.aviso('Não deu para gravar as opções: %s' % e)
            self.mostrar_opcoes()
            return
        self.explicar_regiao(ct.cabecalho(self.cartao.rom(pasta, jogo)))
        self.mostrar_progresso()
        self.atualizar_saves()
        self.aviso('Opções gravadas no cartão.')

    # aba Cartucho
    def montar_cartucho(self):
        a = self.aba_cartucho
        self.quadro_info = ttk.Frame(a, style='Superficie.TFrame')
        self.quadro_info.pack(fill='x')
        ttk.Label(a, text='Nome no menu', style='Secao.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(16, 4))
        self.var_nome = tk.StringVar()
        campo = ttk.Entry(a, textvariable=self.var_nome, width=44)
        campo.pack(anchor='w')
        campo.bind('<Return>', lambda _: self.renomear())
        linha = ttk.Frame(a, style='Superficie.TFrame')
        linha.pack(anchor='w', pady=6)
        self.btn_oficial = ttk.Button(linha, text='Usar o nome oficial', command=self.nome_oficial)
        self.btn_oficial.pack(side='left')
        ttk.Button(linha, text='Renomear', command=self.renomear).pack(side='left', padx=6)
        ttk.Label(a, text='Bandeira', style='Secao.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(16, 2))
        ttk.Label(a, text='Clique para marcar até três. O nome do arquivo ganha a região, '
                          'e o console mostra a bandeira.', style='Fraco.TLabel',
                  background=SUPERFICIE, wraplength=440, justify='left').pack(anchor='w')
        grade = ttk.Frame(a, style='Superficie.TFrame')
        grade.pack(anchor='w', pady=6)
        self.botoes_bandeira = []
        for b, nome in enumerate(ct.BANDEIRAS):
            foto = ImageTk.PhotoImage(imagem_bandeira(b))
            self.fotos['escolha%d' % b] = foto
            moldura = tk.Frame(grade, bg=SUPERFICIE, padx=3, pady=3)
            moldura.grid(row=b // 7, column=b % 7, padx=1, pady=1)
            bt = tk.Button(moldura, image=foto, relief='flat', bd=0, bg=SUPERFICIE, activebackground=LINHA,
                           highlightthickness=0, cursor='hand2', command=lambda b=b: self.trocar_bandeira(b))
            bt.pack()
            self.botoes_bandeira.append(moldura)
        linha_b = ttk.Frame(a, style='Superficie.TFrame')
        linha_b.pack(anchor='w')
        self.var_bandeiras = tk.StringVar()
        ttk.Label(linha_b, textvariable=self.var_bandeiras, style='Superficie.TLabel').pack(side='left')
        ttk.Button(linha_b, text='Usar a do cartucho', command=lambda: self.aplicar_bandeiras([])).pack(
            side='left', padx=10)
        ttk.Button(a, text='Remover do cartão…', command=self.remover_jogo).pack(anchor='w', side='bottom')
        self.oficial = None

    # -- cartao e pastas
    def escolher_cartao(self):
        d = filedialog.askdirectory(title='Escolha a raiz do cartão (a que tem a pasta TECTOY)')
        if d:
            self.abrir_cartao(d)

    def abrir_cartao(self, raiz):
        caminho = os.path.normpath(raiz)
        formato = ct.formato_do_cartao(raiz)
        if formato and formato not in ('FAT32', 'FAT'):
            messagebox.showwarning('GhuLoader', 'O cartão em %s está em %s, e o GhuLoader só lê FAT32.\n\n'
                                   'Copie para o PC o que tem nele, formate o cartão em FAT32 e abra de novo. '
                                   'A parte "Cartão SD" do README explica como.' % (caminho, formato))
        novo_cartao = False
        if not os.path.isdir(os.path.join(raiz, 'TECTOY', 'ROM')):
            if not messagebox.askyesno('GhuLoader', '%s não tem a pasta TECTOY/ROM.\n\nSe este é um cartão novo '
                                       'para o Mega Drive, o GhuLoader cria nele as pastas TECTOY/ROM/JOGOS e '
                                       'TECTOY/SYS. Criar?' % caminho):
                return
            try:
                ct.preparar_cartao(raiz)
            except OSError as e:
                messagebox.showerror('GhuLoader', 'Não deu para criar as pastas: %s' % e)
                return
            novo_cartao = True
        self.preparo.parar(calado=True)
        self.resumos.clear()
        self.lendo.clear()
        self.cartao = ct.Cartao(raiz)
        perigo = self.cartao.arquivos_de_atualizacao()
        if perigo:
            messagebox.showwarning('GhuLoader', 'A pasta TECTOY/SYS tem %s.\n\nO console grava arquivos BOOT0/BOOT1 '
                                   'na memória interna ao ligar. Se não foi você que pôs, apague antes de '
                                   'ligar o console com este cartão.' % ', '.join(perigo))
        novo = self.cartao.criar_saves()
        self.var_raiz.set('Cartão em %s' % (caminho if len(caminho) <= 28 else '…' + caminho[-26:]))
        self.tk.title('GhuLoader: cartão em %s' % caminho)
        self.var_padrao.set(dict(ct.PADROES)[self.cartao.config['padrao']])
        if novo_cartao:
            self.encher_pastas('JOGOS')
            self.aviso('Pastas criadas. Instale o GhuLoader em Boot loader… e ponha os jogos com Adicionar '
                       'jogos…, ou copie as ROMs direto para a pasta e use Preparar a pasta.')
            return
        self.encher_pastas()
        self.vazio('Escolha uma pasta à esquerda.')
        if not self.cartao.menus_no_sys():
            self.aviso('Este cartão ainda não tem o GhuLoader. Clique em Boot loader… para instalar.')
        else:
            self.aviso('Cartão aberto, com um arquivo de saves novo.' if novo else 'Cartão aberto.')

    # -- boot loader: o MDI.BIN do release mais novo no GitHub
    def boot_loader(self):
        if not self.cartao:
            self.aviso('Escolha o cartão primeiro.')
            return
        self.aviso('Procurando o GhuLoader mais novo no GitHub…')
        self.tarefa(ct.ultimo_boot_loader, (), self.boot_loader_achado)

    def boot_loader_achado(self, r):
        versao, dados = r
        tipo, atual = self.cartao.boot_loader()
        if atual == dados:
            self.aviso('O cartão já tem o GhuLoader %s, o mais novo.' % versao)
            return
        if tipo == 'outro':
            texto = ('Instalar o GhuLoader %s no cartão?\n\nO menu que está lá vai para TECTOY/ORIGINAL. '
                     'Para voltar a ele, é só copiar o arquivo de volta para TECTOY/SYS.' % versao)
        elif tipo == 'ghuloader':
            texto = 'Atualizar o GhuLoader do cartão para a versão %s?' % versao
        else:
            texto = 'Instalar o GhuLoader %s no cartão?' % versao
        if messagebox.askyesno('GhuLoader', texto):
            self.tarefa(self.cartao.instalar_boot_loader, (dados, versao),
                        lambda _: self.aviso('GhuLoader %s instalado em TECTOY/SYS/MDI.BIN.' % versao))

    def encher_pastas(self, escolher=None):
        self.lista_pastas.delete(0, 'end')
        for p in self.cartao.pastas():
            self.lista_pastas.insert('end', p)
        if escolher in self.cartao.pastas():
            i = self.cartao.pastas().index(escolher)
            self.lista_pastas.selection_set(i)
            self.lista_pastas.see(i)
            self.mudou_pasta()

    def mudou_pasta(self, _=None):
        sel = self.lista_pastas.curselection()
        if not sel:
            return
        self.pasta = self.lista_pastas.get(sel[0])
        self.encher_jogos()
        self.vazio('Escolha um jogo da lista.' if self.arvore.get_children() else
                   'Pasta vazia. Use Adicionar jogos para copiar ROMs do PC para ela, ou copie as ROMs '
                   'direto para a pasta do cartão e use Preparar a pasta.')
        if not any(p == self.pasta for p, _ in self.lendo):
            self.avisar_compatibilidade(self.pasta)

    def encher_jogos(self):
        self.arvore.delete(*self.arvore.get_children())
        if not self.pasta or not self.cartao:
            return
        pasta, b, faltam = self.pasta, self.busca(), []
        for arq in self.cartao.jogos(pasta):
            nome = ct.nome_no_menu(arq)
            if b and b not in nome.lower() and b not in arq.lower():
                continue
            r = self.resumos.get((pasta, arq))
            if r is None:
                faltam.append(arq)
            r = r or LENDO
            self.arvore.insert('', 'end', iid=arq, values=self.linha_jogo(arq, r), tags=self.marca_jogo(r))
        self.ler_resumos(pasta, faltam)

    @staticmethod
    def linha_jogo(arq, resumo):
        return (ct.nome_no_menu(arq),) + tuple(resumo[:4])

    @staticmethod
    def marca_jogo(resumo):
        """jogo que nao roda fica vermelho na lista; que pode nao rodar, laranja"""
        compat = resumo[4]
        return (compat[0],) if compat and compat[0] != ct.compat.LIMITE else ()

    def avisar_compatibilidade(self, pasta):
        """quantos jogos da pasta nao rodam ou podem nao rodar, se algum"""
        niveis = [r[4][0] for (p, _), r in self.resumos.items() if p == pasta and r[4]]
        nao, talvez = niveis.count(ct.compat.NAO_RODA), niveis.count(ct.compat.TALVEZ)
        partes = []
        if nao:
            partes.append('%d %s neste console (em vermelho)' % (nao, 'jogo não roda' if nao == 1 else 'jogos não rodam'))
        if talvez:
            jogos = '' if nao else ' jogo' if talvez == 1 else ' jogos'
            partes.append('%d%s %s (em laranja)' % (talvez, jogos, 'pode não rodar' if talvez == 1 else 'podem não rodar'))
        if partes:
            self.aviso('Nesta pasta, %s. Clique no jogo para ver o motivo.' % ' e '.join(partes))

    def ler_resumos(self, pasta, lista):
        """o resumo de cada jogo vem de varios arquivos do cartao: le fora da
        janela e preenche a lista aos poucos"""
        lista = [a for a in lista if (pasta, a) not in self.lendo]
        if not lista:
            return
        self.lendo.update((pasta, a) for a in lista)
        cartao = self.cartao

        def trabalho():
            lote = []
            for k, arq in enumerate(lista):
                try:
                    lote.append((arq, cartao.resumo(pasta, arq)))
                except OSError:
                    lote.append((arq, None))
                if len(lote) == 20 or k == len(lista) - 1:
                    self.na_janela(lambda feitos=lote, fim=k == len(lista) - 1:
                                   self.resumos_lidos(cartao, pasta, feitos, fim))
                    lote = []
        self.tarefa(trabalho, ())

    def resumos_lidos(self, cartao, pasta, lote, fim):
        if cartao is not self.cartao:
            return
        for arq, r in lote:
            self.lendo.discard((pasta, arq))
            if r is not None:
                self.mostrar_resumo(pasta, arq, r)
        if fim and pasta == self.pasta:
            self.avisar_compatibilidade(pasta)

    def mostrar_resumo(self, pasta, arq, r):
        self.resumos[(pasta, arq)] = r
        if pasta == self.pasta and self.arvore.exists(arq):
            self.arvore.item(arq, values=self.linha_jogo(arq, r), tags=self.marca_jogo(r))
            if arq == self.jogo:
                self.mostrar_compatibilidade(r[4])

    def atualizar_linha(self, arq, pasta=None):
        pasta = pasta or self.pasta
        try:
            self.mostrar_resumo(pasta, arq, self.cartao.resumo(pasta, arq))
        except OSError:
            self.resumos.pop((pasta, arq), None)

    def esquecer(self, arq):
        """o resumo de um jogo que mudou de nome ou saiu do cartao"""
        self.resumos.pop((self.pasta, arq), None)

    def nova_pasta(self):
        if not self.cartao:
            return
        nome = DialogoTexto(self.tk, 'Nova pasta', 'Nome da pasta no cartão', 'Criar pasta').resultado
        if not nome:
            return
        if ct.PROIBIDOS.search(nome):
            messagebox.showerror('GhuLoader', 'O nome não pode ter \\ / : * ? " < > |')
            return
        try:
            self.cartao.nova_pasta(nome.strip())
        except OSError as e:
            messagebox.showerror('GhuLoader', 'Não deu para criar a pasta: %s' % e)
            return
        self.encher_pastas(nome.strip())

    # -- jogo escolhido
    def mudou_jogo(self, _=None):
        sel = self.arvore.selection()
        if not sel:
            return
        self.jogo = sel[0]
        self.mostrar_painel()
        self.redesenhar_cabecalho()
        self.procurar_compatibilidade()
        self.var_tipo.set(self.cartao.imagem(self.pasta, self.jogo)['tipo'])
        self.previa()
        self.carregar_cheats()
        self.mostrar_save()
        self.mostrar_opcoes()
        self.mostrar_cartucho()

    def redesenhar_cabecalho(self):
        """o que o lancador mostra: nome, bandeira, ano e o disquete de quem salva"""
        c = ct.cabecalho(self.cartao.rom(self.pasta, self.jogo))
        self.var_titulo.set(ct.nome_no_menu(self.jogo))
        self.lbl_titulo.configure(font=FONTE_JOGO, foreground=PRETO,
                                  wraplength=max(self.painel.winfo_width() - 24, 360))
        for w in self.linha_info.winfo_children():
            w.destroy()
        for k, b in enumerate(ct.bandeiras(self.jogo, c)):
            foto = ImageTk.PhotoImage(imagem_bandeira(b))
            self.fotos['bandeira%d' % k] = foto
            ttk.Label(self.linha_info, image=foto).pack(side='left', padx=(0, 6))
        if ct.ano(c):
            ttk.Label(self.linha_info, text=ct.ano(c), foreground=CINZA, font=FONTE_TITULO).pack(side='left', padx=(2, 10))
        if c[0x1B0:0x1B2] == b'RA':
            foto = ImageTk.PhotoImage(imagem_disquete())
            self.fotos['disquete'] = foto
            ttk.Label(self.linha_info, image=foto).pack(side='left')

    def procurar_compatibilidade(self):
        """do resumo da lista; se ele ainda nao chegou, le fora da janela"""
        r = self.resumos.get((self.pasta, self.jogo))
        if r:
            self.mostrar_compatibilidade(r[4])
            return
        self.mostrar_compatibilidade(None)
        pasta, jogo = self.pasta, self.jogo

        def pronto(compat):
            if (pasta, jogo) == (self.pasta, self.jogo):
                self.mostrar_compatibilidade(compat)
        self.tarefa(self.cartao.compatibilidade, (pasta, jogo), pronto)

    def mostrar_compatibilidade(self, compat):
        if not compat:
            self.lbl_compat.pack_forget()
            return
        nivel, texto = compat
        self.lbl_compat.configure(text='%s. %s' % (ct.compat.TITULOS[nivel], texto), foreground=COR_COMPAT[nivel],
                                  font=FONTE_TITULO if nivel != ct.compat.LIMITE else FONTE,
                                  wraplength=max(self.painel.winfo_width() - 24, 360))
        self.lbl_compat.pack(anchor='w', pady=(4, 0))

    # imagem
    def previa(self):
        pasta, jogo = self.pasta, self.jogo
        escolha = dict(self.cartao.imagem(pasta, jogo))
        self.desenhar(self.tela_original, None, 'Carregando…')
        self.desenhar(self.tela_console, None, 'Carregando…')
        self.mostrar_fonte(escolha, None)

        def trabalho():
            tipo = self.cartao.tipo_imagem(pasta, jogo)
            nome = self.cartao.nome_libretro(pasta, jogo, tipo) if tipo in ct.capas.PASTA_TIPO else None
            orig, formato = self.cartao.imagem_original(pasta, jogo, escolha)
            if not orig:
                return nome, None
            return nome, (Image.open(orig).convert('RGB'), cap.gerar_com_previa(orig, formato)[1])

        def pronto(r):
            if (pasta, jogo) != (self.pasta, self.jogo):
                return
            nome, imgs = r
            self.mostrar_fonte(escolha, nome)
            if not imgs:
                self.desenhar(self.tela_original, None)
                self.desenhar(self.tela_console, None)
                return
            orig, final = imgs
            self.desenhar(self.tela_original, orig)
            self.desenhar(self.tela_console, final.resize((final.width * 2, final.height * 2), Image.NEAREST))
        self.tarefa(trabalho, (), pronto)

    def mostrar_fonte(self, escolha, nome):
        """a linha de onde vem a imagem, com o botao que serve para ela.
        nome: (nome no libretro, escolhido a mao) ou None enquanto procura"""
        tipo = escolha['tipo']
        self.btn_fonte.pack_forget()
        if tipo == 'nenhuma':
            self.var_fonte.set('O console mostra só o nome do jogo.')
            return
        if tipo == 'propria':
            self.var_fonte.set('Do PC: %s' % os.path.basename(escolha.get('arquivo', '')))
            self.btn_fonte.configure(text='Trocar imagem…', command=self.trocar_imagem_propria)
        elif nome is None:
            self.var_fonte.set('Procurando no libretro…')
            return
        elif nome[0]:
            self.var_fonte.set('Do libretro: %s%s' % (legivel(nome[0]), ', escolhida por você' if nome[1] else ''))
            self.btn_fonte.configure(text='Escolher outra versão…', command=self.escolher_libretro)
        else:
            self.var_fonte.set('O libretro não tem um jogo com este nome. Procure por outro nome ou use uma imagem do PC.')
            self.btn_fonte.configure(text='Procurar no libretro…', command=self.escolher_libretro)
        self.btn_fonte.pack(side='right')

    def escolher_libretro(self):
        if self.jogo:
            DialogoLibretro(self, self.pasta, self.jogo)

    def pedir_imagem_do_pc(self):
        """{'tipo': 'propria', ...} com o arquivo escolhido, ou None"""
        arq = filedialog.askopenfilename(title='Imagem para %s' % ct.nome_no_menu(self.jogo),
                                         filetypes=[('Imagens', '*.png *.jpg *.jpeg *.bmp *.gif')])
        if not arq:
            return None
        w, h = Image.open(arq).size
        return {'tipo': 'propria', 'arquivo': arq, 'formato': 'capa' if h > w else 'tela'}

    def trocar_imagem_propria(self):
        valor = self.pedir_imagem_do_pc()
        if valor:
            self.cartao.escolher_imagem(self.pasta, self.jogo, valor)
            self.gravar_imagem(self.pasta, self.jogo)

    def mudou_tipo(self):
        if not self.jogo:
            return
        t = self.var_tipo.get()
        valor = {'tipo': t}
        if t == 'propria':
            valor = self.pedir_imagem_do_pc()
            if not valor:
                self.var_tipo.set(self.cartao.imagem(self.pasta, self.jogo)['tipo'])
                return
        self.cartao.escolher_imagem(self.pasta, self.jogo, valor)
        self.gravar_imagem(self.pasta, self.jogo)

    def gravar_imagem(self, pasta, jogo, depois=None):
        def pronto(ok):
            self.atualizar_linha(jogo, pasta)
            if depois:
                depois(ok)
            elif jogo == self.jogo:
                self.previa()
                self.aviso('Imagem gravada no cartão.' if ok else 'Sem imagem para gravar.')
        self.tarefa(self.cartao.gerar_imagem, (pasta, jogo), pronto)

    def mudou_padrao(self, _=None):
        if not self.cartao:
            return
        self.cartao.config['padrao'] = next(v for v, n in ct.PADROES if n == self.var_padrao.get())
        self.cartao.salvar_config()
        self.aviso('Padrão trocado. Use Preparar a pasta para refazer as imagens.')
        self.resumos.clear()        # a coluna Imagem mostra o tipo
        self.encher_jogos()

    # cheats
    def carregar_cheats(self):
        self.cheats = ct.ler_cheats(self.cartao.cht(self.pasta, self.jogo))
        self.encher_cheats()

    def encher_cheats(self, escolher=None):
        t = self.lista_cheats
        t.delete(*t.get_children())
        if not self.cheats:
            t.insert('', 'end', iid='vazio', text='Nenhum cheat. Use Buscar no libretro ou Novo cheat.',
                     tags=('vazio',))
            self.cheat_mudou()
            return
        for ar, nome in ((True, 'Action Replay'), (False, 'Game Genie')):
            grupo = [(i, c) for i, c in enumerate(self.cheats) if c['ar'] == ar]
            if not grupo:
                continue
            on = sum(c['ligado'] for _, c in grupo)
            raiz = 'ar' if ar else 'gg'
            t.insert('', 'end', iid=raiz, text='%s  %d%s' % (nome, len(grupo), ', %d ligados' % on if on else ''),
                     open=True, tags=('grupo',))
            for i, c in grupo:
                cods = ct.codigo_em_texto(*c['codigos'][0]) if c['codigos'] else ''
                if len(c['codigos']) > 1:
                    cods += '  +%d' % (len(c['codigos']) - 1)
                t.insert(raiz, 'end', iid=str(i), text=('●  ' if c['ligado'] else '○  ') + c['desc'],
                         values=(cods,), tags=('ligado',) if c['ligado'] else ())
        if escolher is not None and t.exists(str(escolher)):
            t.selection_set(str(escolher))
            t.see(str(escolher))
        self.cheat_mudou()

    def cheat_escolhido(self):
        sel = self.lista_cheats.selection()
        return int(sel[0]) if sel and sel[0].isdigit() else None

    def cheat_mudou(self):
        estado = '!disabled' if self.cheat_escolhido() is not None else 'disabled'
        self.btn_editar_cheat.state([estado])
        self.btn_remover_cheat.state([estado])

    def salvar_cheats(self, escolher=None):
        n = ct.gravar_cheats(self.cartao.cht(self.pasta, self.jogo), self.cheats)
        if n < len(self.cheats):
            self.aviso('O arquivo de cheats tem limite de 4 KB: ficaram %d de %d.' % (n, len(self.cheats)))
            self.cheats = self.cheats[:n]
        else:
            self.aviso('Cheats gravados no cartão.')
        self.encher_cheats(escolher)
        self.atualizar_linha(self.jogo)

    def trocar_cheat(self):
        i = self.cheat_escolhido()
        if i is None:
            return
        self.cheats[i]['ligado'] = not self.cheats[i]['ligado']
        self.salvar_cheats(i)

    def editar_selecionado(self):
        i = self.cheat_escolhido()
        if i is not None:
            self.editar_cheat(i)

    def editar_cheat(self, i):
        if not self.jogo:
            return
        atual = self.cheats[i] if i is not None else None
        texto_inicial = ' + '.join(ct.codigo_em_texto(*x) for x in atual['codigos']) if atual else ''
        r = DialogoCheat(self.tk, atual['desc'] if atual else '', texto_inicial).resultado
        if not r:
            return
        desc, texto, codigos, ar = r
        novo = {'desc': desc, 'codigos': codigos, 'ar': ar, 'ligado': atual['ligado'] if atual else True}
        proprios = [p for p in self.cartao.cheats_proprios(self.pasta, self.jogo)
                    if not atual or p['desc'] != atual['desc']]
        proprios.append({'desc': desc, 'codigo': texto})
        self.cartao.guardar_cheats_proprios(self.pasta, self.jogo, proprios)
        if atual:
            self.cheats[i] = novo
        else:
            self.cheats.insert(0, novo)
            i = 0
        self.salvar_cheats(i)

    def remover_cheat(self):
        i = self.cheat_escolhido()
        if i is None:
            return
        desc = self.cheats[i]['desc']
        if not messagebox.askyesno('GhuLoader', 'Remover o cheat "%s"?' % desc):
            return
        proprios = [p for p in self.cartao.cheats_proprios(self.pasta, self.jogo) if p['desc'] != desc]
        self.cartao.guardar_cheats_proprios(self.pasta, self.jogo, proprios)
        del self.cheats[i]
        self.salvar_cheats()

    def buscar_cheats(self):
        pasta, jogo = self.pasta, self.jogo
        if not jogo:
            return
        self.aviso('Buscando cheats no libretro…')

        def pronto(n):
            if (pasta, jogo) == (self.pasta, self.jogo):
                self.carregar_cheats()
            self.atualizar_linha(jogo, pasta)
            self.aviso('%d cheats no cartão.' % n if n else 'O libretro não tem cheats para este jogo.')
        self.tarefa(self.cartao.gerar_cheats, (pasta, jogo), pronto)

    # save
    def mostrar_save(self):
        curto, det = self.cartao.situacao_save(self.pasta, self.jogo)
        if not curto:
            self.quadro_save.pack_forget()
            dma = os.path.exists(self.cartao.pat(self.pasta, self.jogo))
            self.lbl_sem_save.configure(text='Este jogo não salva progresso.' + (
                ' O patch dele traz só as correções de DMA.' if dma else ''))
            self.lbl_sem_save.pack(anchor='w')
            return
        self.lbl_sem_save.pack_forget()
        self.quadro_save.pack(fill='both', expand=True)
        self.var_save_det.set(det)
        self.mostrar_progresso()

    def mostrar_progresso(self):
        """o save que o console gravou para este jogo, no RKSAVES.BIN"""
        cab = ct.cabecalho(self.cartao.rom(self.pasta, self.jogo))
        try:
            e = self.cartao.saves().achar(cab)
        except OSError:
            e = None
        tem = bool(e and e.tam)
        if tem:
            texto = '%s gravados pelo console.' % tamanho(e.tam)
        else:
            texto = 'Ainda sem save no cartão. O console grava na primeira vez que o jogo salvar.'
        self.var_progresso.set(texto)
        self.btn_exportar.state(['!disabled' if tem else 'disabled'])
        self.btn_apagar_save.state(['!disabled' if tem else 'disabled'])
        self.btn_importar.state(['!disabled' if rksaves.pode_importar(cab) else 'disabled'])

    def exportar_save(self):
        pasta, jogo = self.pasta, self.jogo
        destino = filedialog.asksaveasfilename(
            title='Exportar o save de %s' % ct.nome_no_menu(jogo), defaultextension='.srm',
            initialfile=os.path.splitext(jogo)[0] + '.srm', filetypes=[('Save de emulador', '*.srm')])
        if destino:
            self.tarefa(self.cartao.exportar_save, (pasta, jogo, destino),
                        lambda _: self.aviso('Save exportado para %s.' % os.path.normpath(destino)))

    def importar_save(self):
        pasta, jogo = self.pasta, self.jogo
        origem = filedialog.askopenfilename(
            title='Save para %s' % ct.nome_no_menu(jogo),
            filetypes=[('Saves de emulador', '*.srm *.sav *.ram *.bin'), ('Todos', '*.*')])
        if not origem:
            return
        e = self.cartao.save_do_jogo(pasta, jogo)
        if e and e.tam and not messagebox.askyesno(
                'GhuLoader', 'O cartão já tem um save de %s.\n\nTrocar pelo do arquivo? O save de agora se '
                             'perde, a não ser que você exporte antes.' % ct.nome_no_menu(jogo)):
            return

        def pronto(_):
            self.aviso('Save importado. O jogo começa dele na próxima vez.')
            if (pasta, jogo) == (self.pasta, self.jogo):
                self.mostrar_progresso()
            self.atualizar_saves()
        self.tarefa(self.cartao.importar_save, (pasta, jogo, origem), pronto)

    def apagar_save(self):
        pasta, jogo = self.pasta, self.jogo
        e = self.cartao.save_do_jogo(pasta, jogo)
        if not e or not messagebox.askyesno(
                'GhuLoader', 'Apagar o save de %s?\n\nO jogo volta a começar do zero. Exporte antes '
                             'se quiser guardar.' % ct.nome_no_menu(jogo)):
            return
        self.cartao.apagar_save(e)
        self.mostrar_progresso()
        self.atualizar_saves()
        self.aviso('Save apagado.')

    # -- janela com todos os saves
    def abrir_saves(self):
        if not self.cartao:
            self.aviso('Escolha o cartão primeiro.')
            return
        if self.janela_saves and self.janela_saves.top.winfo_exists():
            self.janela_saves.top.lift()
            return
        self.janela_saves = JanelaSaves(self)

    def atualizar_saves(self):
        if self.janela_saves and self.janela_saves.top.winfo_exists():
            self.janela_saves.carregar()

    def ir_para(self, pasta, arq):
        """escolhe a pasta e o jogo nas colunas da janela principal"""
        if pasta not in self.cartao.pastas():
            self.aviso('O jogo está em %s, que não é uma pasta da lista.' % pasta)
            return
        if not getattr(self.busca_campo, 'guia', False):
            self.var_busca.set('')
        self.encher_pastas(pasta)
        if self.arvore.exists(arq):
            self.arvore.selection_set(arq)
            self.arvore.see(arq)
        self.abas.select(self.aba_save)
        self.tk.lift()

    def gerar_patch(self):
        pasta, jogo = self.pasta, self.jogo
        if not jogo:
            return
        self.aviso('Analisando o jogo…')

        def pronto(r):
            tipo, n, ee = r
            textos = {'patch': 'Patch gravado: %d escritas trocadas.' % n,
                      'banco': 'Patch gravado: %d escritas, com a troca de banco do jogo grande.' % n,
                      'word': 'Patch gravado: %d escritas de word avisam o console na hora do save.' % n
                              if n else 'Este jogo já grava sem patch. O console percebe em alguns segundos.',
                      'eeprom': ('Patch gravado: %d escritas nos pinos do EEPROM, que o console passa a '
                                 'imitar.' % n) if ee and n else
                                'Save em EEPROM de placa %s: o GhuLoader ainda não imita esse chip.'
                                % (ee.nome_placa if ee else 'desconhecida'),
                      'sem': 'Este jogo não salva progresso.'}
            self.aviso(textos[tipo])
            self.atualizar_linha(jogo, pasta)
            if (pasta, jogo) == (self.pasta, self.jogo):
                self.mostrar_save()
                if tipo == 'word' and not n:
                    self.var_save_det.set('Este jogo já grava sem patch. O console percebe em alguns segundos.')
        self.tarefa(self.cartao.gerar_patch, (pasta, jogo), pronto)

    # cartucho
    def mostrar_cartucho(self):
        for w in self.quadro_info.winfo_children():
            w.destroy()
        rom = self.cartao.rom(self.pasta, self.jogo)
        dados = ct.info_cartucho(rom) + [('Arquivo', self.jogo)]
        for i, (k, v) in enumerate(dados):
            ttk.Label(self.quadro_info, text=k, style='Fraco.TLabel', background=SUPERFICIE).grid(
                row=i, column=0, sticky='w', pady=1)
            ttk.Label(self.quadro_info, text=v, style='Superficie.TLabel').grid(row=i, column=1, sticky='w', padx=12)
        self.var_nome.set(os.path.splitext(self.jogo)[0])
        self.mostrar_bandeiras()
        self.oficial = None
        self.btn_oficial.state(['disabled'])
        jogo = self.jogo

        def pronto(nome):
            if jogo == self.jogo and nome:
                self.oficial = nome
                self.btn_oficial.state(['!disabled'])
        self.tarefa(ct.capas.nome_no_intro, (rom,), pronto)

    def mostrar_bandeiras(self):
        c = ct.cabecalho(self.cartao.rom(self.pasta, self.jogo))
        atuais = ct.bandeiras(self.jogo, c)
        do_nome = any(g for g in re.findall(r'\(([^)]*)\)', self.jogo)
                      if all(p.strip().lower() in ct.MARCAS for p in g.split(',')))
        for b, moldura in enumerate(self.botoes_bandeira):
            moldura.configure(bg=VERMELHO if b in atuais else SUPERFICIE)
        nomes = ', '.join(ct.BANDEIRAS[b] for b in atuais) or 'nenhuma'
        self.var_bandeiras.set(nomes + ('' if do_nome else ' (do cartucho)'))

    def trocar_bandeira(self, b):
        atuais = ct.bandeiras(self.jogo, ct.cabecalho(self.cartao.rom(self.pasta, self.jogo)))
        lista = [x for x in atuais if x != b] if b in atuais else (atuais + [b])[-3:]
        if b == 6:
            lista = [6] if 6 not in atuais else []
        else:
            lista = [x for x in lista if x != 6]
        self.aplicar_bandeiras(lista)

    def aplicar_bandeiras(self, lista):
        if not self.jogo:
            return
        try:
            novo = self.cartao.definir_bandeiras(self.pasta, self.jogo, lista)
        except OSError as e:
            messagebox.showerror('GhuLoader', 'Não deu para renomear o arquivo: %s' % e)
            return
        if novo != self.jogo:
            self.esquecer(self.jogo)
            self.jogo = novo
            self.encher_jogos()
            if self.arvore.exists(novo):
                self.arvore.selection_set(novo)
                self.arvore.see(novo)
            self.aviso('Bandeira trocada: o arquivo agora se chama %s.' % novo)
        self.redesenhar_cabecalho()
        self.mostrar_bandeiras()
        self.var_nome.set(os.path.splitext(self.jogo)[0])

    def nome_oficial(self):
        if self.oficial:
            self.var_nome.set(ct.PROIBIDOS.sub('', self.oficial))

    def renomear(self):
        if not self.jogo:
            return
        novo = self.var_nome.get().strip()
        if not novo or novo == os.path.splitext(self.jogo)[0]:
            return
        if ct.PROIBIDOS.search(novo):
            messagebox.showerror('GhuLoader', 'O nome não pode ter \\ / : * ? " < > |')
            return
        try:
            antigo, self.jogo = self.jogo, self.cartao.renomear(self.pasta, self.jogo, novo)
        except OSError as e:
            messagebox.showerror('GhuLoader', 'Não deu para renomear: %s' % e)
            return
        self.esquecer(antigo)
        self.encher_jogos()
        if self.arvore.exists(self.jogo):
            self.arvore.selection_set(self.jogo)
            self.arvore.see(self.jogo)
        self.aviso('Renomeado. O save continua valendo.')

    def remover_jogo(self):
        if not self.jogo:
            return
        nome = ct.nome_no_menu(self.jogo)
        if not messagebox.askyesno('GhuLoader', 'Apagar %s do cartão?\n\nA ROM, a imagem, os cheats e o patch '
                                           'saem do cartão. O save fica guardado.' % nome):
            return
        self.cartao.remover(self.pasta, self.jogo)
        self.esquecer(self.jogo)
        self.encher_jogos()
        self.vazio('%s foi removido.' % nome)

    # -- varios jogos
    def adicionar_jogos(self):
        if not self.cartao:
            return
        if not self.pasta:
            messagebox.showinfo('GhuLoader', 'Escolha primeiro a pasta do cartão que vai receber os jogos.')
            return
        arqs = filedialog.askopenfilenames(
            title='ROMs para a pasta %s' % self.pasta,
            filetypes=[('ROMs do Mega Drive', '*.bin *.md *.gen *.smd *.zip'), ('Todos', '*.*')])
        if arqs:
            self.preparo.pedir(self.pasta, list(arqs), copiar=True)

    def preparar_pasta(self):
        if self.cartao and self.pasta:
            self.preparo.pedir(self.pasta, self.cartao.jogos(self.pasta), copiar=False)

    def preparar_tudo(self):
        if not self.cartao:
            self.aviso('Escolha o cartão primeiro.')
            return
        for pasta in self.cartao.pastas():
            jogos = self.cartao.jogos(pasta)
            if jogos:
                self.preparo.pedir(pasta, jogos, copiar=False)

    def jogo_preparado(self, pasta, arq, resumo, novo):
        """um jogo da fila ficou pronto: a linha dele e, se estiver aberto, o painel"""
        self.mostrar_resumo(pasta, arq, resumo)
        if pasta != self.pasta:
            return
        if novo and not self.arvore.exists(arq):
            self.encher_jogos()
        if arq == self.jogo:
            self.var_tipo.set(self.cartao.imagem(pasta, arq)['tipo'])
            self.previa()
            self.carregar_cheats()
            self.mostrar_save()

    def escolher_jogo(self, pasta, arq):
        if pasta == self.pasta and self.arvore.exists(arq):
            self.arvore.selection_set(arq)
            self.arvore.see(arq)

    def rodar(self):
        self.tk.mainloop()


class Preparo:
    """A fila de preparo. Cada pedido (uma pasta, ou os jogos adicionados)
    entra no fim da fila, e os jogos rodam em varios processos ao mesmo
    tempo: a analise do patch ocupa o processador, e imagem e cheats esperam
    a rede."""

    def __init__(self, app):
        self.app = app
        self.pedidos = []
        self.futuros = {}       # (pasta, item) -> trabalho na fila
        self.processos = None
        self.listas = 'faltam'  # as listas do libretro: 'faltam', 'baixando' ou 'prontas'

    def pedir(self, pasta, itens, copiar):
        novos = [i for i in itens if (pasta, i) not in self.futuros]
        if not novos:
            self.app.aviso(('A pasta %s já está na fila.' if itens else 'A pasta %s não tem jogos.') % pasta)
            return
        itens = novos
        p = {'pasta': pasta, 'itens': itens, 'copiar': copiar, 'feitos': [], 'erros': [], 'nao_rodam': [],
             'enviado': False}
        self.pedidos.append(p)
        for i in itens:
            self.futuros[(pasta, i)] = None
        if self.listas == 'prontas':
            self.enviar()
        elif self.listas == 'faltam':
            # baixadas antes, senao cada processo baixaria as suas
            self.listas = 'baixando'
            self.app.aviso('Baixando as listas de imagens e cheats do libretro…')
            f = self.app.rapidos.submit(ct.baixar_listas)
            f.add_done_callback(lambda f: self.app.na_janela(lambda: self.listas_prontas(f)))
        self.mostrar()

    def listas_prontas(self, f):
        """sem as listas a fila segue: o patch nao precisa da rede"""
        self.listas = 'faltam' if f.exception() else 'prontas'
        if f.exception():
            self.app.aviso('Sem as listas do libretro (%s): os jogos ficam sem imagem e cheats.'
                           % ct.motivo(f.exception()))
        else:
            self.app.aviso('')
        self.enviar()

    def pool(self):
        if self.processos is None:
            self.processos = ProcessPoolExecutor(max_workers=max(1, min(6, (os.cpu_count() or 2) - 1)))
        return self.processos

    def soltar(self):
        """fila vazia: fecha os processos, que guardam a memoria da analise
        (o max_tasks_per_child do Python 3.13 trava a fila)"""
        if self.processos and not self.pedidos:
            self.processos.shutdown(wait=False)
            self.processos = None

    def enviar(self):
        raiz = self.app.cartao.raiz
        for p in self.pedidos:
            if p['enviado']:
                continue
            p['enviado'] = True
            for item in p['itens']:
                try:
                    f = self.pool().submit(ct.preparar_jogo, raiz, p['pasta'], item, p['copiar'])
                except RuntimeError:        # processos quebrados: abre outros
                    self.processos = None
                    f = self.pool().submit(ct.preparar_jogo, raiz, p['pasta'], item, p['copiar'])
                self.futuros[(p['pasta'], item)] = f
                f.add_done_callback(lambda f, p=p, item=item: self.app.na_janela(
                    lambda: self.terminou(p, item, f)))

    def terminou(self, p, item, f):
        if self.futuros.get((p['pasta'], item)) is f:
            del self.futuros[(p['pasta'], item)]
        if f.cancelled():
            return
        try:
            arq, resumo, erros = f.result()
        except BrokenProcessPool:
            arq, resumo, erros = None, None, ['o processo de preparo parou']
            self.processos = None
        except Exception as e:      # noqa: BLE001 (vai para o aviso)
            arq, resumo, erros = None, None, [ct.motivo(e)]
        if arq and resumo:
            self.app.jogo_preparado(p['pasta'], arq, resumo, p['copiar'])
        if p not in self.pedidos:       # parado no meio
            return
        if resumo and resumo[4] and resumo[4][0] == ct.compat.NAO_RODA:
            p['nao_rodam'].append(ct.nome_no_menu(arq))
        nome = ct.nome_no_menu(arq or os.path.basename(item))
        if erros:
            p['erros'].append((nome, erros[0]))
        else:
            p['feitos'].append(arq)
        if len(p['feitos']) + len(p['erros']) == len(p['itens']):
            self.pedidos.remove(p)
            self.app.aviso(self.relatorio(p))
            if p['copiar'] and p['feitos']:
                self.app.escolher_jogo(p['pasta'], min(p['feitos'], key=str.lower))
            self.soltar()
        self.mostrar()

    @staticmethod
    def relatorio(p):
        n = len(p['feitos'])
        if p['copiar']:
            texto = '%d %s em %s.' % (n, 'jogo adicionado' if n == 1 else 'jogos adicionados', p['pasta'])
        else:
            texto = 'Pasta %s pronta: %d %s.' % (p['pasta'], n, 'jogo preparado' if n == 1 else 'jogos preparados')
        if p['erros']:
            nomes = ', '.join(nome for nome, _ in p['erros'][:3])
            mais = ' e mais %d' % (len(p['erros']) - 3) if len(p['erros']) > 3 else ''
            texto += ' Não deu certo em %s%s (%s).' % (nomes, mais, p['erros'][0][1])
        if p['nao_rodam']:
            n = len(p['nao_rodam'])
            texto += ' %s neste console: %s.' % ('Não roda' if n == 1 else 'Não rodam',
                                                 ', '.join(p['nao_rodam'][:3]) + (' e mais %d' % (n - 3) if n > 3 else ''))
        return texto

    def mostrar(self):
        a = self.app
        if not self.pedidos:
            a.quadro_fila.pack_forget()
            return
        atual = self.pedidos[0]
        n = len(atual['feitos']) + len(atual['erros'])
        texto = '%s %s: %d de %d' % ('Adicionando em' if atual['copiar'] else 'Preparando', atual['pasta'],
                                     n, len(atual['itens']))
        depois = [p['pasta'] for p in self.pedidos[1:]]
        if depois:
            texto += '. Na fila: ' + ', '.join(depois[:3])
            if len(depois) > 3:
                texto += ' e mais %d' % (len(depois) - 3)
        a.var_fila.set(texto)
        total = sum(len(p['itens']) for p in self.pedidos)
        a.progresso.configure(maximum=total,
                              value=sum(len(p['feitos']) + len(p['erros']) for p in self.pedidos))
        if not a.quadro_fila.winfo_manager():
            a.quadro_fila.pack(side='right', before=a.lbl_status)

    def parar(self, calado=False):
        """tira da fila o que nao comecou; o que ja esta rodando termina"""
        if not self.pedidos:
            return
        for f in self.futuros.values():
            if f:
                f.cancel()
        self.futuros.clear()
        self.pedidos.clear()
        self.soltar()
        self.mostrar()
        if not calado:
            self.app.aviso('Fila parada. Os jogos que já estavam sendo preparados terminam em alguns segundos.')

    def encerrar(self):
        self.parar(calado=True)
        if self.processos:
            self.processos.shutdown(wait=False, cancel_futures=True)


class JanelaSaves:
    """todos os saves do RKSAVES.BIN: exportar, apagar, abrir o jogo e mais lugares"""

    def __init__(self, app):
        self.app = app
        self.top = tk.Toplevel(app.tk)
        self.top.title('Saves do cartão')
        self.top.geometry('820x540')
        self.top.minsize(600, 360)
        self.top.configure(bg=FUNDO)
        self.top.transient(app.tk)
        self.top.bind('<Escape>', lambda _: self.top.destroy())
        self.indice = {}
        self.entradas = {}

        cab = ttk.Frame(self.top, padding=(12, 10, 12, 6))
        cab.pack(fill='x')
        self.var_lugares = tk.StringVar()
        ttk.Label(cab, textvariable=self.var_lugares, style='Secao.TLabel').pack(side='left')
        self.btn_mais = ttk.Button(cab, text='Mais 256 lugares (+8 MB)', command=self.mais_lugares)
        self.btn_mais.pack(side='right')

        quadro = ttk.Frame(self.top, padding=(12, 0))
        quadro.pack(fill='both', expand=True)
        self.arvore = ttk.Treeview(quadro, columns=('jogo', 'pasta', 'save', 'opcoes'), show='headings',
                                   selectmode='browse')
        for col, nome, larg in (('jogo', 'Jogo', 300), ('pasta', 'Pasta', 200),
                                ('save', 'Save', 80), ('opcoes', 'Opções', 150)):
            self.arvore.heading(col, text=nome, anchor='w')
            self.arvore.column(col, width=larg, minwidth=50, anchor='w', stretch=col == 'jogo')
        self.arvore.bind('<Delete>', lambda _: self.apagar())
        com_rolagem(quadro, self.arvore)
        self.arvore.bind('<<TreeviewSelect>>', lambda _: self.escolheu())
        self.arvore.bind('<Double-1>', lambda _: self.ir_para())
        self.var_detalhe = tk.StringVar()
        ttk.Label(self.top, textvariable=self.var_detalhe, wraplength=790, justify='left',
                  padding=(12, 8, 12, 0)).pack(fill='x')

        rodape = ttk.Frame(self.top, padding=(12, 8, 12, 10))
        rodape.pack(fill='x')
        self.btn_ir = ttk.Button(rodape, text='Abrir o jogo', command=self.ir_para)
        self.btn_ir.pack(side='left')
        self.btn_exportar = ttk.Button(rodape, text='Exportar…', command=self.exportar)
        self.btn_exportar.pack(side='left', padx=6)
        self.btn_apagar = ttk.Button(rodape, text='Apagar…', command=self.apagar)
        self.btn_apagar.pack(side='left')
        self.var_status = tk.StringVar()
        ttk.Label(rodape, textvariable=self.var_status, style='Fraco.TLabel').pack(side='right')
        centralizar(self.top, app.tk)
        self.carregar()
        self.app.tarefa(self.app.cartao.indice_roms, (self.progresso,), self.casou)
        self.var_status.set('Procurando as ROMs de cada save…')

    def progresso(self, n, total):
        """roda fora da janela: manda o texto pela fila"""
        self.app.fila.put((lambda _: self.var_status.set('Lendo os cabeçalhos das ROMs: %d de %d…'
                                                         % (n, total)), None, None))

    def casou(self, indice):
        self.indice = indice
        self.var_status.set('')
        self.carregar()

    def carregar(self):
        sel = self.arvore.selection()
        self.arvore.delete(*self.arvore.get_children())
        s = self.app.cartao.saves()
        usadas, livres = s.entradas()
        self.var_lugares.set('%d de %d lugares em uso' % (len(usadas), s.capacidade()))
        self.entradas = {str(e.slot): e for e in usadas}
        linhas = []
        for e in usadas:
            roms = self.indice.get(e.chave, [])
            if len(roms) > 1:
                pasta = '%d ROMs' % len(roms)
            elif roms:
                pasta = roms[0][0]
            else:
                pasta = '' if not self.indice else 'não está no cartão'
            nome = self.nome(e)
            linhas.append((nome.lower(), e, nome, pasta))
        for _, e, nome, pasta in sorted(linhas, key=lambda t: t[0]):
            self.arvore.insert('', 'end', iid=str(e.slot),
                               values=(nome, pasta, tamanho(e.tam) if e.tam else 'só opções',
                                       rksaves.descrever_opcoes(e.opcoes)))
        if sel and self.arvore.exists(sel[0]):
            self.arvore.selection_set(sel[0])
        self.escolheu()

    def escolhida(self):
        sel = self.arvore.selection()
        return self.entradas.get(sel[0]) if sel else None

    def nome(self, e):
        """o nome da ROM; com varias ROMs no mesmo save, o do cartucho"""
        roms = self.indice.get(e.chave, [])
        return ct.nome_no_menu(roms[0][1]) if len(roms) == 1 else e.nome.title()

    def escolheu(self):
        e = self.escolhida()
        tem = bool(e and e.tam)
        self.btn_exportar.state(['!disabled' if tem else 'disabled'])
        self.btn_apagar.state(['!disabled' if e else 'disabled'])
        self.btn_ir.state(['!disabled' if e and e.chave in self.indice else 'disabled'])
        roms = self.indice.get(e.chave, []) if e else []
        if e and not e.tam:
            self.var_detalhe.set('Este jogo não tem save. O lugar guarda só as opções do botão C (%s). '
                                 'Apagar volta as opções ao padrão.'
                                 % (rksaves.descrever_opcoes(e.opcoes) or 'padrão'))
        elif len(roms) > 1:
            self.var_detalhe.set('Estas %d ROMs têm o mesmo cabeçalho, e o console usa este mesmo save para '
                                 'todas: %s.' % (len(roms), '; '.join('%s (%s)' % (a, p) for p, a in roms)))
        elif roms:
            self.var_detalhe.set('Arquivo: %s/%s' % roms[0])
        else:
            self.var_detalhe.set('')

    def ir_para(self):
        e = self.escolhida()
        if e and e.chave in self.indice:
            self.app.ir_para(*self.indice[e.chave][0])

    def exportar(self):
        e = self.escolhida()
        if not e:
            return
        nome = self.nome(e)
        destino = filedialog.asksaveasfilename(parent=self.top, title='Exportar o save de %s' % nome,
                                               defaultextension='.srm', initialfile=nome + '.srm',
                                               filetypes=[('Save de emulador', '*.srm')])
        if destino:
            self.app.tarefa(self.app.cartao.exportar_entrada, (e, destino),
                            lambda _: self.var_status.set('Exportado para %s.' % os.path.normpath(destino)))

    def apagar(self):
        e = self.escolhida()
        if not e:
            return
        nome = self.nome(e)
        if e.tam:
            pergunta = ('Apagar o save de %s?\n\nO jogo volta a começar do zero. Exporte antes se quiser '
                        'guardar.' % nome)
        else:
            pergunta = 'Voltar as opções de %s ao padrão?' % nome
        if not messagebox.askyesno('GhuLoader', pergunta, parent=self.top):
            return
        self.app.cartao.apagar_save(e)
        self.carregar()
        self.var_status.set('Save apagado.' if e.tam else 'Opções de volta ao padrão.')
        if self.app.jogo:
            self.app.mostrar_progresso()

    def mais_lugares(self):
        self.btn_mais.state(['disabled'])
        self.var_status.set('Aumentando o arquivo de saves…')

        def pronto(_):
            self.btn_mais.state(['!disabled'])
            self.var_status.set('Pronto: mais 256 lugares.')
            self.carregar()
        self.app.tarefa(self.app.cartao.aumentar_saves, (), pronto)


class DialogoLibretro:
    """escolhe a versao do jogo no acervo do libretro: busca, tipo de imagem e previa"""
    TIPOS = (('capa', 'Capa'), ('titulo', 'Tela de título'), ('tela', 'Tela do jogo'))

    def __init__(self, app, pasta, jogo):
        self.app, self.pasta, self.jogo = app, pasta, jogo
        tipo = app.cartao.tipo_imagem(pasta, jogo)
        self.var_tipo = tk.StringVar(value=tipo if tipo in ct.capas.PASTA_TIPO else 'capa')
        self.nomes, self.achados, self.atual, self.vez = [], [], None, 0
        self.top = tk.Toplevel(app.tk)
        self.top.title('Versão no libretro: %s' % ct.nome_no_menu(jogo))
        self.top.geometry('900x560')
        self.top.minsize(700, 420)
        self.top.configure(bg=FUNDO)
        self.top.transient(app.tk)

        corpo = ttk.Frame(self.top, style='Superficie.TFrame', padding=14)
        corpo.pack(fill='both', expand=True, padx=12, pady=(12, 0))
        esq = ttk.Frame(corpo, style='Superficie.TFrame')
        esq.pack(side='left', fill='both', expand=True)
        tipos = ttk.Frame(esq, style='Superficie.TFrame')
        tipos.pack(fill='x')
        for v, n in self.TIPOS:
            ttk.Radiobutton(tipos, text=n, value=v, variable=self.var_tipo, style='Opcao.TRadiobutton',
                            command=self.carregar).pack(side='left', padx=(0, 12))
        self.var_busca = tk.StringVar()
        busca = ttk.Entry(esq, textvariable=self.var_busca)
        busca.pack(fill='x', pady=8)
        busca.bind('<Down>', lambda _: self.descer())
        self.var_busca.trace_add('write', lambda *_: self.filtrar())
        quadro = ttk.Frame(esq, style='Superficie.TFrame')
        quadro.pack(fill='both', expand=True)
        self.lista = tk.Listbox(quadro, exportselection=False, activestyle='none', bg='#FFFFFF', fg=PRETO,
                                selectbackground=PRETO, selectforeground='#FFFFFF', relief='flat',
                                highlightthickness=1, highlightbackground=LINHA, highlightcolor=PRETO,
                                font=FONTE)
        com_rolagem(quadro, self.lista)
        self.lista.bind('<<ListboxSelect>>', lambda _: self.escolheu())
        self.lista.bind('<Double-1>', lambda _: self.usar())

        lado = ttk.Frame(corpo, style='Superficie.TFrame', padding=(16, 0, 0, 0))
        lado.pack(side='left', fill='y')
        ttk.Label(lado, text='Prévia', style='Fraco.TLabel', background=SUPERFICIE).pack(anchor='w', pady=(0, 2))
        self.tela = tk.Canvas(lado, width=280, height=300, bg=FUNDO, highlightthickness=0)
        self.tela.pack()
        self.var_nome = tk.StringVar()
        ttk.Label(lado, textvariable=self.var_nome, style='Superficie.TLabel', wraplength=280,
                  justify='left').pack(anchor='w', pady=(8, 0))

        rodape = ttk.Frame(self.top, padding=12)
        rodape.pack(fill='x')
        bt = ttk.Button(rodape, text='Automática', command=self.automatica)
        bt.pack(side='left')
        Dica(bt, 'Volta a deixar o configurador escolher a versão sozinho')
        self.var_status = tk.StringVar()
        ttk.Label(rodape, textvariable=self.var_status, style='Fraco.TLabel').pack(side='left', padx=10)
        ttk.Button(rodape, text='Cancelar', command=self.top.destroy).pack(side='right')
        ttk.Button(rodape, text='Usar esta versão', style='Principal.TButton',
                   command=self.usar).pack(side='right', padx=6)
        self.top.bind('<Escape>', lambda _: self.top.destroy())
        self.top.bind('<Return>', lambda _: self.usar())
        centralizar(self.top, app.tk)
        self.top.grab_set()
        busca.focus_set()
        self.carregar()

    def carregar(self):
        tipo = self.var_tipo.get()
        self.var_status.set('Lendo o acervo do libretro…')
        cartao, pasta, jogo = self.app.cartao, self.pasta, self.jogo

        def pronto(r):
            if not self.top.winfo_exists() or tipo != self.var_tipo.get():
                return
            self.nomes, (self.atual, _) = r
            if not self.var_busca.get():
                self.var_busca.set(re.sub(r'\s*[\(\[].*', '', legivel(self.atual or ct.nome_no_menu(jogo))))
            else:
                self.filtrar()
        self.app.tarefa(lambda: (cartao.nomes_libretro(tipo), cartao.nome_libretro(pasta, jogo, tipo)),
                        (), pronto)

    def filtrar(self):
        termos = self.var_busca.get().lower().replace('&', ' ').split()
        sel = self.escolhido() or self.atual
        self.achados = [n for n in self.nomes if all(t in legivel(n).lower() for t in termos)][:500]
        self.lista.delete(0, 'end')
        for n in self.achados:
            self.lista.insert('end', legivel(n) + ('   (em uso)' if n == self.atual else ''))
        if sel in self.achados:
            i = self.achados.index(sel)
            self.lista.selection_set(i)
            self.lista.see(i)
        n = len(self.achados)
        self.var_status.set('%d versões' % n if n > 1 else '1 versão' if n else 'Nada com esse nome.')
        self.escolheu()

    def descer(self):
        if self.achados:
            self.lista.focus_set()
            if not self.lista.curselection():
                self.lista.selection_set(0)
                self.escolheu()

    def escolhido(self):
        sel = self.lista.curselection()
        return self.achados[sel[0]] if sel and sel[0] < len(self.achados) else None

    def escolheu(self):
        nome, tipo = self.escolhido(), self.var_tipo.get()
        self.vez += 1
        vez = self.vez
        self.var_nome.set(legivel(nome) if nome else '')
        if not nome:
            self.app.desenhar(self.tela, None, 'Escolha uma versão na lista')
            return
        self.app.desenhar(self.tela, None, 'Carregando…')

        def pronto(img):
            if self.top.winfo_exists() and vez == self.vez:
                self.app.desenhar(self.tela, img)
        self.app.tarefa(lambda: Image.open(self.app.cartao.imagem_libretro(tipo, nome)).convert('RGB'),
                        (), pronto)

    def usar(self):
        nome, tipo = self.escolhido(), self.var_tipo.get()
        if not nome:
            return
        c = self.app.cartao
        c.escolher_libretro(self.pasta, self.jogo, nome)
        if c.tipo_imagem(self.pasta, self.jogo) != tipo:
            c.escolher_imagem(self.pasta, self.jogo, {'tipo': tipo})
            if self.jogo == self.app.jogo:
                self.app.var_tipo.set(tipo)
        self.app.gravar_imagem(self.pasta, self.jogo)
        self.top.destroy()

    def automatica(self):
        self.app.cartao.escolher_libretro(self.pasta, self.jogo, None)
        self.app.gravar_imagem(self.pasta, self.jogo)
        self.top.destroy()


class Dialogo(simpledialog.Dialog):
    """janela de pergunta no tema do configurador: fundo cinza, botao vermelho
    para confirmar, Esc cancela, aberta no meio da janela principal"""
    TEXTO_OK = 'OK'
    ENTER_CONFIRMA = True

    def __init__(self, pai, titulo):
        self.resultado = None
        super().__init__(pai, titulo)

    def body(self, f):
        self.configure(bg=FUNDO)
        f.configure(bg=FUNDO, padx=14, pady=10)
        return self.corpo(f)

    def buttonbox(self):
        caixa = ttk.Frame(self, padding=(14, 0, 14, 12))
        ttk.Button(caixa, text='Cancelar', command=self.cancel).pack(side='right')
        ttk.Button(caixa, text=self.TEXTO_OK, style='Principal.TButton', command=self.ok).pack(side='right', padx=6)
        self.bind('<Escape>', self.cancel)
        if self.ENTER_CONFIRMA:
            self.bind('<Return>', self.ok)
        caixa.pack(fill='x')


class DialogoTexto(Dialogo):
    """uma linha de texto, como o nome de uma pasta"""

    def __init__(self, pai, titulo, rotulo, ok):
        self.rotulo, self.TEXTO_OK = rotulo, ok
        super().__init__(pai, titulo)

    def corpo(self, f):
        ttk.Label(f, text=self.rotulo).pack(anchor='w')
        self.var = tk.StringVar()
        e = ttk.Entry(f, textvariable=self.var, width=40)
        e.pack(fill='x', pady=(4, 0))
        return e

    def apply(self):
        self.resultado = self.var.get().strip()


class DialogoCheat(Dialogo):
    """descricao e codigos (Game Genie ou Action Replay), conferidos enquanto digita"""
    TEXTO_OK = 'Salvar cheat'
    ENTER_CONFIRMA = False      # Enter nos codigos e uma linha nova

    def __init__(self, pai, desc, codigos):
        self.desc0, self.codigos0 = desc, codigos
        super().__init__(pai, 'Editar cheat' if desc else 'Novo cheat')

    def corpo(self, f):
        ttk.Label(f, text='Descrição').grid(row=0, column=0, sticky='w')
        self.var_desc = tk.StringVar(value=self.desc0)
        e = ttk.Entry(f, textvariable=self.var_desc, width=46)
        e.grid(row=1, column=0, sticky='we', pady=(2, 10))
        ttk.Label(f, text='Códigos').grid(row=2, column=0, sticky='w')
        self.txt = tk.Text(f, width=46, height=4, font='TkFixedFont', relief='flat',
                           highlightthickness=1, highlightbackground=LINHA)
        self.txt.insert('1.0', self.codigos0)
        self.txt.grid(row=3, column=0, sticky='we', pady=2)
        self.txt.bind('<KeyRelease>', lambda _: self.conferir())
        ttk.Label(f, text='Game Genie como ABLT-CA9Y ou Action Replay como FFFE12:0009. '
                          'Vários códigos: separe com + ou um por linha.',
                  style='Fraco.TLabel', wraplength=380, justify='left').grid(row=4, column=0, sticky='w')
        self.var_conf = tk.StringVar()
        self.lbl_conf = ttk.Label(f, textvariable=self.var_conf)
        self.lbl_conf.grid(row=5, column=0, sticky='w', pady=(8, 0))
        self.conferir()
        return e

    def conferir(self):
        codigos, ar, ruins = ct.decodificar_texto(self.txt.get('1.0', 'end'))
        if ruins:
            self.var_conf.set('Código que não existe: %s' % ', '.join(ruins[:3]))
            self.lbl_conf.configure(foreground=VERMELHO)
        elif codigos:
            self.var_conf.set('%d código%s de %s' % (len(codigos), 's' if len(codigos) > 1 else '',
                                                     'Action Replay' if ar else 'Game Genie'))
            self.lbl_conf.configure(foreground=CINZA)
        else:
            self.var_conf.set('')
        return codigos, ar, ruins

    def validate(self):
        codigos, _, ruins = self.conferir()
        if not self.var_desc.get().strip():
            messagebox.showerror('GhuLoader', 'Escreva uma descrição para o cheat.', parent=self)
            return False
        if ruins or not codigos:
            messagebox.showerror('GhuLoader', 'Corrija os códigos antes de salvar.', parent=self)
            return False
        if len(codigos) > 8:
            messagebox.showerror('GhuLoader', 'Um cheat pode ter até 8 códigos.', parent=self)
            return False
        return True

    def apply(self):
        texto = self.txt.get('1.0', 'end').strip()
        codigos, ar, _ = ct.decodificar_texto(texto)
        self.resultado = (self.var_desc.get().strip(), texto, codigos, ar)


if __name__ == '__main__':
    multiprocessing.freeze_support()
    Janela(sys.argv[1] if len(sys.argv) > 1 else ct.achar_cartao()).rodar()
