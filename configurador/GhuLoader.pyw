"""GhuLoader.pyw - abre o configurador do cartao sem janela de terminal (clique duplo)."""
import multiprocessing
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import configurador  # noqa: E402

# os processos do preparo carregam este arquivo de novo: so a janela abre aqui
if __name__ == '__main__':
    multiprocessing.freeze_support()
    configurador.Janela(configurador.ct.achar_cartao()).rodar()
