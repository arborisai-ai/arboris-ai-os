# main.py
import numpy as np
import pyqpanda3.core as pq
from pyvqnet.tensor.tensor import QTensor

def test_quantum_hardware_node():
    print("Iniciando simulação local do Arboris AI...")
    # Criação de uma máquina virtual de simulação por CPU
    qvm = pq.CPUQVM()
    
    # Alocação de recursos quânticos básicos de simulação
    qubits = range(2)
    prog = pq.QProg()
    cir = pq.QCircuit()
    
    # Construção de um estado de emaranhamento simples (Bell State)
    cir << pq.H(0) << pq.CNOT(0, 1)
    prog << cir
    
    print("Circuito lógico compilado com sucesso pelo QPanda3!")
    print(prog)

if __name__ == "__main__":
    test_quantum_hardware_node()