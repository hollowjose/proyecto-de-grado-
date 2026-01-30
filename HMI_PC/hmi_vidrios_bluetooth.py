"""
============================================================
HMI PC - SISTEMA EVALUACION VIDRIOS POLARIZADOS
============================================================

Interfaz grafica para PC que se comunica con el Arduino
receptor via Bluetooth HC-05/HC-06.

Requisitos:
    pip install pyserial openpyxl matplotlib

============================================================
"""

import tkinter as tk
from tkinter import ttk, messagebox, scrolledtext
import serial
import serial.tools.list_ports
import threading
import time
from datetime import datetime
import os
import openpyxl
from openpyxl.styles import Font, PatternFill, Alignment, Border, Side
from openpyxl.chart import LineChart, Reference
from openpyxl.chart.marker import Marker
from openpyxl.drawing.fill import SolidColorFillProperties, ColorChoice
import matplotlib.pyplot as plt
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure

class VidriosHMI:
    def __init__(self, root):
        self.root = root
        self.root.title("Sistema Evaluacion Vidrios Polarizados v7.1 BLUETOOTH")
        self.root.geometry("1400x900")
        self.root.configure(bg='#1a1a2e')

        # Variables
        self.serial_port = None
        self.is_monitoring = False
        self.test_in_progress = False
        self.test_start_time = 0
        self.test_duration = 60
        self.data_history = []
        self.max_history = 120
        self.read_thread = None
        self.auto_reconnect = False
        self.reconnect_attempts = 0

        # Datos de sensores
        self.sensor_data = {
            'v1': {'lux': 0, 'ir': 0, 'temp': 0, 'uv': 0},
            'v2': {'lux': 0, 'ir': 0, 'temp': 0, 'uv': 0},
            'ext': {'lux': 0, 'ir': 0, 'temp': 0, 'uv': 0},
            'valid': False
        }

        # Historial para graficas en tiempo real
        self.graph_history = {
            'time': [],
            'v1_lux': [], 'v2_lux': [], 'ext_lux': [],
            'v1_temp': [], 'v2_temp': [], 'ext_temp': [],
            'v1_uv': [], 'v2_uv': [], 'ext_uv': []
        }

        self.create_widgets()
        self.update_bluetooth_ports()

    def create_widgets(self):
        # ========== HEADER ==========
        header_frame = tk.Frame(self.root, bg='#16213e', height=60)
        header_frame.pack(fill='x', pady=(0, 5))

        title_label = tk.Label(
            header_frame,
            text="SISTEMA EVALUACION VIDRIOS - BLUETOOTH HC-06",
            font=('Arial', 18, 'bold'),
            bg='#16213e',
            fg='#00d9ff'
        )
        title_label.pack(pady=15)

        # ========== CONEXION BLUETOOTH ==========
        connection_frame = tk.Frame(self.root, bg='#1a1a2e')
        connection_frame.pack(fill='x', padx=20, pady=5)

        tk.Label(
            connection_frame,
            text="Bluetooth:",
            font=('Arial', 10, 'bold'),
            bg='#1a1a2e',
            fg='#00d9ff'
        ).pack(side='left', padx=5)

        self.port_combo = ttk.Combobox(connection_frame, width=45, font=('Arial', 10), state='readonly')
        self.port_combo.pack(side='left', padx=5)

        self.refresh_btn = tk.Button(
            connection_frame,
            text="Buscar",
            command=self.update_bluetooth_ports,
            bg='#0f3460',
            fg='white',
            font=('Arial', 9, 'bold'),
            relief='flat',
            padx=10
        )
        self.refresh_btn.pack(side='left', padx=2)

        self.connect_btn = tk.Button(
            connection_frame,
            text="Conectar Bluetooth",
            command=self.toggle_connection,
            bg='#00d9ff',
            fg='black',
            font=('Arial', 10, 'bold'),
            relief='flat',
            padx=15
        )
        self.connect_btn.pack(side='left', padx=5)

        self.status_label = tk.Label(
            connection_frame,
            text="Desconectado",
            font=('Arial', 10, 'bold'),
            bg='#1a1a2e',
            fg='#ff4757'
        )
        self.status_label.pack(side='left', padx=10)

        # Checkbox de reconexion automatica
        self.auto_reconnect_var = tk.BooleanVar()
        self.auto_reconnect_check = tk.Checkbutton(
            connection_frame,
            text="Auto-reconectar",
            variable=self.auto_reconnect_var,
            bg='#1a1a2e',
            fg='white',
            selectcolor='#0f3460',
            activebackground='#1a1a2e',
            activeforeground='white',
            font=('Arial', 9),
            command=self.toggle_auto_reconnect
        )
        self.auto_reconnect_check.pack(side='left', padx=10)

        # Informacion de ayuda
        self.help_label = tk.Label(
            connection_frame,
            text="Emparejar HC-06 primero (PIN: 1234)",
            font=('Arial', 8, 'italic'),
            bg='#1a1a2e',
            fg='#95afc0'
        )
        self.help_label.pack(side='right', padx=10)

        # ========== CONTROL DE PRUEBA ==========
        test_frame = tk.Frame(self.root, bg='#16213e')
        test_frame.pack(fill='x', padx=20, pady=5)

        self.start_test_btn = tk.Button(
            test_frame,
            text="INICIAR PRUEBA (60s)",
            command=self.start_test,
            bg='#2ed573',
            fg='black',
            font=('Arial', 12, 'bold'),
            relief='flat',
            padx=25,
            pady=12,
            state='disabled'
        )
        self.start_test_btn.pack(side='left', padx=10)

        self.stop_test_btn = tk.Button(
            test_frame,
            text="DETENER",
            command=self.stop_test,
            bg='#ff4757',
            fg='white',
            font=('Arial', 12, 'bold'),
            relief='flat',
            padx=25,
            pady=12,
            state='disabled'
        )
        self.stop_test_btn.pack(side='left', padx=10)

        self.progress_label = tk.Label(
            test_frame,
            text="",
            font=('Arial', 14, 'bold'),
            bg='#16213e',
            fg='#ffa502'
        )
        self.progress_label.pack(side='left', padx=15)

        # Boton de informacion
        self.info_btn = tk.Button(
            test_frame,
            text="Info Sistema",
            command=self.show_system_info,
            bg='#0f3460',
            fg='white',
            font=('Arial', 10),
            relief='flat',
            padx=15,
            state='disabled'
        )
        self.info_btn.pack(side='right', padx=10)

        # ========== CONTENEDOR PRINCIPAL ==========
        main_container = tk.Frame(self.root, bg='#1a1a2e')
        main_container.pack(fill='both', expand=True, padx=20, pady=5)

        # Panel izquierdo (datos)
        left_panel = tk.Frame(main_container, bg='#1a1a2e')
        left_panel.pack(side='left', fill='both', expand=True, padx=(0, 10))

        # Panel derecho (graficas)
        right_panel = tk.Frame(main_container, bg='#1a1a2e')
        right_panel.pack(side='right', fill='both', expand=True)

        # ========== DATOS EN TIEMPO REAL (Izquierda) ==========
        data_frame = tk.Frame(left_panel, bg='#1a1a2e')
        data_frame.pack(fill='x', pady=5)

        columns = ['VIDRIO 1', 'VIDRIO 2', 'EXTERIOR']
        colors = ['#00d9ff', '#ff006e', '#ffbe0b']
        self.data_labels = {}

        for idx, (col, color) in enumerate(zip(columns, colors)):
            col_frame = tk.Frame(data_frame, bg='#0f3460', relief='solid', bd=2)
            col_frame.grid(row=0, column=idx, padx=5, pady=5, sticky='nsew')

            tk.Label(
                col_frame,
                text=col,
                font=('Arial', 11, 'bold'),
                bg=color,
                fg='black',
                pady=6
            ).pack(fill='x')

            sensor_key = ['v1', 'v2', 'ext'][idx]
            self.data_labels[sensor_key] = {}

            params = [
                ('LUZ', 'lux', 'lux'),
                ('IR', 'ir', ''),
                ('TEMP', 'temp', 'C'),
                ('UV', 'uv', 'mW/cm2')
            ]

            for param_name, param_key, unit in params:
                param_frame = tk.Frame(col_frame, bg='#16213e')
                param_frame.pack(fill='x', padx=6, pady=4)

                tk.Label(
                    param_frame,
                    text=param_name,
                    font=('Arial', 8),
                    bg='#16213e',
                    fg='#95afc0',
                    anchor='w'
                ).pack(fill='x')

                value_label = tk.Label(
                    param_frame,
                    text="--",
                    font=('Arial', 13, 'bold'),
                    bg='#16213e',
                    fg=color,
                    anchor='w'
                )
                value_label.pack(fill='x')

                if unit:
                    tk.Label(
                        param_frame,
                        text=unit,
                        font=('Arial', 7),
                        bg='#16213e',
                        fg='#95afc0',
                        anchor='w'
                    ).pack(fill='x')

                self.data_labels[sensor_key][param_key] = value_label

        data_frame.grid_columnconfigure(0, weight=1)
        data_frame.grid_columnconfigure(1, weight=1)
        data_frame.grid_columnconfigure(2, weight=1)

        # ========== COMPARACION ==========
        comparison_frame = tk.Frame(left_panel, bg='#16213e')
        comparison_frame.pack(fill='x', pady=5)

        tk.Label(
            comparison_frame,
            text="COMPARACION",
            font=('Arial', 10, 'bold'),
            bg='#16213e',
            fg='white'
        ).pack(pady=3)

        self.comparison_text = tk.Text(
            comparison_frame,
            height=3,
            font=('Arial', 9),
            bg='#0f3460',
            fg='white',
            relief='flat',
            padx=10,
            pady=5
        )
        self.comparison_text.pack(fill='x', padx=10, pady=3)

        # ========== LOG ==========
        log_frame = tk.Frame(left_panel, bg='#1a1a2e')
        log_frame.pack(fill='both', expand=True, pady=5)

        tk.Label(
            log_frame,
            text="LOG DE EVENTOS",
            font=('Arial', 9, 'bold'),
            bg='#1a1a2e',
            fg='#95afc0'
        ).pack(anchor='w')

        self.log_text = scrolledtext.ScrolledText(
            log_frame,
            height=8,
            font=('Consolas', 8),
            bg='#0a0e27',
            fg='#00ff00',
            wrap=tk.WORD
        )
        self.log_text.pack(fill='both', expand=True)

        # ========== GRAFICAS EN TIEMPO REAL (Derecha) ==========
        graphs_frame = tk.Frame(right_panel, bg='#0f3460', relief='solid', bd=2)
        graphs_frame.pack(fill='both', expand=True)

        tk.Label(
            graphs_frame,
            text="GRAFICAS EN TIEMPO REAL",
            font=('Arial', 11, 'bold'),
            bg='#16213e',
            fg='#00d9ff',
            pady=5
        ).pack(fill='x')

        # Crear figura de matplotlib
        self.fig = Figure(figsize=(6, 8), facecolor='#0f3460')

        # Subplots para cada parametro
        self.ax_lux = self.fig.add_subplot(311)
        self.ax_temp = self.fig.add_subplot(312)
        self.ax_uv = self.fig.add_subplot(313)

        for ax in [self.ax_lux, self.ax_temp, self.ax_uv]:
            ax.set_facecolor('#1a1a2e')
            ax.tick_params(colors='white', labelsize=8)
            ax.spines['bottom'].set_color('#95afc0')
            ax.spines['top'].set_color('#95afc0')
            ax.spines['left'].set_color('#95afc0')
            ax.spines['right'].set_color('#95afc0')
            ax.grid(True, alpha=0.2, color='#95afc0')

        self.ax_lux.set_ylabel('Lux', color='white', fontsize=9)
        self.ax_temp.set_ylabel('Temp (C)', color='white', fontsize=9)
        self.ax_uv.set_ylabel('UV (mW/cm2)', color='white', fontsize=9)
        self.ax_uv.set_xlabel('Tiempo (s)', color='white', fontsize=9)

        self.fig.tight_layout(pad=2)

        # Integrar matplotlib en tkinter
        self.canvas = FigureCanvasTkAgg(self.fig, master=graphs_frame)
        self.canvas.get_tk_widget().pack(fill='both', expand=True, padx=5, pady=5)

    def check_port_available(self, port_name):
        """Verificar si un puerto esta realmente disponible y accesible"""
        try:
            # Intentar abrir y cerrar el puerto rapidamente
            test_port = serial.Serial(port_name, 9600, timeout=0.1)
            test_port.close()
            return True
        except (serial.SerialException, OSError):
            return False

    def update_bluetooth_ports(self):
        """Buscar puertos COM que puedan ser HC-06"""
        ports = serial.tools.list_ports.comports()

        bt_ports = []
        active_bt_ports = []

        for port in ports:
            desc = port.description.lower()
            port_name = port.device

            # Verificar si el puerto esta realmente disponible
            is_available = self.check_port_available(port_name)

            # Priorizar puertos Bluetooth
            if any(keyword in desc for keyword in ['bluetooth', 'hc-05', 'hc-06', 'bt']):
                if is_available:
                    display_text = f"{port_name} - {port.description} OK"
                    bt_ports.insert(0, display_text)
                    active_bt_ports.append(port_name)
                else:
                    display_text = f"{port_name} - {port.description} (Desconectado)"
                    bt_ports.append(display_text)
            else:
                if is_available:
                    bt_ports.append(f"{port_name} - {port.description}")

        self.port_combo['values'] = bt_ports

        # NO preseleccionar automaticamente - dejar en blanco
        self.port_combo.set('')

        if bt_ports:
            self.log_message(f"{len(bt_ports)} puerto(s) encontrado(s)")
            if active_bt_ports:
                self.log_message(f"{len(active_bt_ports)} puerto(s) Bluetooth activo(s): {', '.join(active_bt_ports)}")
            else:
                self.log_message("Puertos Bluetooth encontrados pero desconectados")
        else:
            self.log_message("No se encontraron puertos COM")
            self.log_message("Asegurate de emparejar el HC-06 primero")

    def toggle_auto_reconnect(self):
        """Activar/desactivar reconexion automatica"""
        self.auto_reconnect = self.auto_reconnect_var.get()
        if self.auto_reconnect:
            self.log_message("Auto-reconexion activada")
        else:
            self.log_message("Auto-reconexion desactivada")

    def toggle_connection(self):
        if self.serial_port and self.serial_port.is_open:
            self.disconnect()
        else:
            self.connect()

    def connect(self):
        try:
            port_info = self.port_combo.get()
            if not port_info:
                messagebox.showerror("Error", "Selecciona un puerto Bluetooth primero")
                return

            # Extraer solo el nombre del puerto (COMx)
            if ' - ' in port_info:
                port = port_info.split(' - ')[0].strip()
            else:
                port = port_info.strip()

            # Verificar si el puerto esta marcado como desconectado
            if '(Desconectado)' in port_info:
                messagebox.showwarning("Advertencia",
                    f"El puerto {port} esta marcado como desconectado.\n\n"
                    "El dispositivo Bluetooth no esta energizado o no esta disponible.\n"
                    "Por favor:\n"
                    "1. Verifica que el HC-06 este encendido\n"
                    "2. Presiona 'Buscar' para actualizar la lista")
                return

            self.log_message(f"Conectando a {port}...")
            self.log_message("Esperando HC-06...")

            # Conectar con baudrate 9600
            self.serial_port = serial.Serial(port, 9600, timeout=1)
            time.sleep(2.5)  # Esperar estabilizacion del HC-06

            self.serial_port.reset_input_buffer()
            self.serial_port.reset_output_buffer()

            # Probar comunicacion
            self.serial_port.write(b"PING\n")
            time.sleep(0.5)

            self.connect_btn.config(text="Desconectar", bg='#ff4757', fg='white')
            self.status_label.config(text="Conectado (Bluetooth)", fg='#2ed573')
            self.start_test_btn.config(state='normal')
            self.info_btn.config(state='normal')

            self.is_monitoring = True
            self.reconnect_attempts = 0
            self.read_thread = threading.Thread(target=self.read_serial_thread, daemon=True)
            self.read_thread.start()

            self.log_message(f"Conectado a {port} via Bluetooth")
            self.log_message("Esperando inicio de prueba...")

        except serial.SerialException as e:
            error_msg = str(e)
            if "PermissionError" in error_msg or "Access is denied" in error_msg:
                messagebox.showerror("Error de Acceso",
                    "Puerto en uso o sin permisos.\n\n"
                    "Soluciones:\n"
                    "1. Cierra otros programas que usen el puerto\n"
                    "2. Desempareja y vuelve a emparejar el HC-06\n"
                    "3. Reinicia el Bluetooth de Windows\n"
                    "4. Verifica que el Arduino este encendido")
            else:
                messagebox.showerror("Error de Conexion",
                    f"No se pudo conectar al HC-06:\n{error_msg}\n\n"
                    "Verifica:\n"
                    "- El HC-06 esta emparejado (PIN: 1234)\n"
                    "- El Arduino esta encendido\n"
                    "- El puerto COM es correcto\n"
                    "- Los cables TX/RX estan bien conectados")
            self.log_message(f"ERROR: {error_msg}")

        except Exception as e:
            messagebox.showerror("Error", str(e))
            self.log_message(f"ERROR: {str(e)}")

    def disconnect(self):
        self.is_monitoring = False
        self.auto_reconnect = False
        self.auto_reconnect_var.set(False)

        if self.test_in_progress:
            self.stop_test()

        if self.read_thread:
            self.read_thread.join(timeout=1)

        if self.serial_port and self.serial_port.is_open:
            try:
                self.serial_port.write(b"STOP\n")
                time.sleep(0.1)
                self.serial_port.close()
            except:
                pass

        self.connect_btn.config(text="Conectar Bluetooth", bg='#00d9ff', fg='black')
        self.status_label.config(text="Desconectado", fg='#ff4757')
        self.start_test_btn.config(state='disabled')
        self.info_btn.config(state='disabled')
        self.log_message("Desconectado")

    def read_serial_thread(self):
        self.log_message("Hilo de lectura Bluetooth iniciado")

        while self.is_monitoring:
            try:
                if self.serial_port and self.serial_port.is_open and self.serial_port.in_waiting:
                    line = self.serial_port.readline().decode('utf-8', errors='ignore').strip()

                    if line:
                        if line.startswith("V1_L:"):
                            self.parse_sensor_data(line)
                        elif "SYSTEM_READY" in line:
                            self.log_message("Arduino listo (Bluetooth)")
                        elif "ACK_START" in line:
                            self.log_message("Monitoreo ON")
                        elif "ACK_STOP" in line:
                            self.log_message("Monitoreo OFF")
                        elif "PONG" in line:
                            self.log_message("PONG recibido")
                        elif line.startswith("INIT:") or line.startswith("SENSORS:"):
                            self.log_message(f"INFO: {line}")

            except Exception as e:
                self.log_message(f"Error lectura: {str(e)}")

                # Intentar reconectar si esta habilitado
                if self.auto_reconnect and self.reconnect_attempts < 3:
                    self.reconnect_attempts += 1
                    self.log_message(f"Intentando reconectar ({self.reconnect_attempts}/3)...")
                    time.sleep(2)
                    try:
                        self.serial_port.close()
                        time.sleep(1)
                        self.connect()
                        continue
                    except:
                        pass
                break

            time.sleep(0.05)

        self.log_message("Hilo Bluetooth finalizado")

    def show_system_info(self):
        """Mostrar informacion del sistema"""
        if self.serial_port and self.serial_port.is_open:
            try:
                self.serial_port.write(b"INFO\n")
                self.log_message("Solicitando INFO del sistema...")
            except Exception as e:
                self.log_message(f"Error: {str(e)}")

    def parse_sensor_data(self, data):
        # SOLO procesar datos si hay prueba en curso
        if not self.test_in_progress:
            return

        try:
            parts = data.split(',')

            for part in parts:
                if ':' not in part:
                    continue

                key, value = part.split(':', 1)
                val = float(value)

                if key == 'V1_L':
                    self.sensor_data['v1']['lux'] = val
                elif key == 'V1_I':
                    self.sensor_data['v1']['ir'] = val
                elif key == 'V1_T':
                    self.sensor_data['v1']['temp'] = val
                elif key == 'V1_U':
                    self.sensor_data['v1']['uv'] = val
                elif key == 'V2_L':
                    self.sensor_data['v2']['lux'] = val
                elif key == 'V2_I':
                    self.sensor_data['v2']['ir'] = val
                elif key == 'V2_T':
                    self.sensor_data['v2']['temp'] = val
                elif key == 'V2_U':
                    self.sensor_data['v2']['uv'] = val
                elif key == 'EXT_L':
                    self.sensor_data['ext']['lux'] = val
                elif key == 'EXT_I':
                    self.sensor_data['ext']['ir'] = val
                elif key == 'EXT_T':
                    self.sensor_data['ext']['temp'] = val
                elif key == 'EXT_U':
                    self.sensor_data['ext']['uv'] = val

            self.sensor_data['valid'] = True

            # Guardar en historial
            elapsed = time.time() - self.test_start_time
            self.graph_history['time'].append(elapsed)
            self.graph_history['v1_lux'].append(self.sensor_data['v1']['lux'])
            self.graph_history['v2_lux'].append(self.sensor_data['v2']['lux'])
            self.graph_history['ext_lux'].append(self.sensor_data['ext']['lux'])
            self.graph_history['v1_temp'].append(self.sensor_data['v1']['temp'])
            self.graph_history['v2_temp'].append(self.sensor_data['v2']['temp'])
            self.graph_history['ext_temp'].append(self.sensor_data['ext']['temp'])
            self.graph_history['v1_uv'].append(self.sensor_data['v1']['uv'])
            self.graph_history['v2_uv'].append(self.sensor_data['v2']['uv'])
            self.graph_history['ext_uv'].append(self.sensor_data['ext']['uv'])

            # Limitar historial
            if len(self.graph_history['time']) > self.max_history:
                for key in self.graph_history:
                    self.graph_history[key] = self.graph_history[key][-self.max_history:]

            timestamp = time.time() - self.test_start_time
            self.data_history.append({
                'time': timestamp,
                'data': self.sensor_data.copy()
            })

            # Actualizar graficas
            self.update_graphs()
            self.update_display()

        except Exception as e:
            self.log_message(f"Parse error: {str(e)}")

    def update_display(self):
        if not self.sensor_data['valid'] or not self.test_in_progress:
            return

        for sensor in ['v1', 'v2', 'ext']:
            for param in ['lux', 'ir', 'temp', 'uv']:
                value = self.sensor_data[sensor][param]

                if param == 'lux':
                    text = f"{value:.2f}"
                elif param == 'ir':
                    text = f"{int(value)}"
                elif param == 'temp':
                    text = f"{value:.1f}" if value > 0 else "0.0"
                elif param == 'uv':
                    text = f"{value:.3f}"

                self.data_labels[sensor][param].config(text=text)

        self.update_comparison()

    def update_comparison(self):
        if not self.test_in_progress:
            return

        try:
            ext_lux = self.sensor_data['ext']['lux']

            if ext_lux > 0:
                rej_v1 = ((ext_lux - self.sensor_data['v1']['lux']) / ext_lux) * 100
                rej_v2 = ((ext_lux - self.sensor_data['v2']['lux']) / ext_lux) * 100

                text = f"V1: {rej_v1:.1f}%  |  V2: {rej_v2:.1f}%\n"

                if rej_v1 > rej_v2:
                    text += "MEJOR: VIDRIO 1"
                else:
                    text += "MEJOR: VIDRIO 2"

                self.comparison_text.delete('1.0', 'end')
                self.comparison_text.insert('1.0', text)
        except:
            pass

    def update_graphs(self):
        """Actualizar graficas en tiempo real"""
        if not self.test_in_progress or len(self.graph_history['time']) < 2:
            return

        try:
            # Limpiar ejes
            self.ax_lux.clear()
            self.ax_temp.clear()
            self.ax_uv.clear()

            times = self.graph_history['time']

            # Grafica de Luz
            self.ax_lux.plot(times, self.graph_history['v1_lux'],
                           color='#00d9ff', linewidth=2, label='V1')
            self.ax_lux.plot(times, self.graph_history['v2_lux'],
                           color='#ff006e', linewidth=2, label='V2')
            self.ax_lux.plot(times, self.graph_history['ext_lux'],
                           color='#ffbe0b', linewidth=2, label='EXT')
            self.ax_lux.set_ylabel('Lux', color='white', fontsize=9)
            self.ax_lux.legend(loc='upper right', fontsize=7)

            # Grafica de Temperatura
            self.ax_temp.plot(times, self.graph_history['v1_temp'],
                            color='#00d9ff', linewidth=2, label='V1')
            self.ax_temp.plot(times, self.graph_history['v2_temp'],
                            color='#ff006e', linewidth=2, label='V2')
            self.ax_temp.plot(times, self.graph_history['ext_temp'],
                            color='#ffbe0b', linewidth=2, label='EXT')
            self.ax_temp.set_ylabel('Temp (C)', color='white', fontsize=9)
            self.ax_temp.legend(loc='upper right', fontsize=7)

            # Grafica de UV
            self.ax_uv.plot(times, self.graph_history['v1_uv'],
                          color='#00d9ff', linewidth=2, label='V1')
            self.ax_uv.plot(times, self.graph_history['v2_uv'],
                          color='#ff006e', linewidth=2, label='V2')
            self.ax_uv.plot(times, self.graph_history['ext_uv'],
                          color='#ffbe0b', linewidth=2, label='EXT')
            self.ax_uv.set_ylabel('UV (mW/cm2)', color='white', fontsize=9)
            self.ax_uv.set_xlabel('Tiempo (s)', color='white', fontsize=9)
            self.ax_uv.legend(loc='upper right', fontsize=7)

            # Estilo
            for ax in [self.ax_lux, self.ax_temp, self.ax_uv]:
                ax.set_facecolor('#1a1a2e')
                ax.tick_params(colors='white', labelsize=8)
                ax.spines['bottom'].set_color('#95afc0')
                ax.spines['top'].set_color('#95afc0')
                ax.spines['left'].set_color('#95afc0')
                ax.spines['right'].set_color('#95afc0')
                ax.grid(True, alpha=0.2, color='#95afc0')

            self.canvas.draw()

        except Exception as e:
            self.log_message(f"Error grafica: {str(e)}")

    def start_test(self):
        if not self.serial_port or not self.serial_port.is_open:
            messagebox.showerror("Error", "No hay conexion Bluetooth")
            return

        try:
            self.serial_port.write(b"START\n")
            self.test_in_progress = True
            self.test_start_time = time.time()
            self.data_history = []

            # Limpiar historial de graficas
            for key in self.graph_history:
                self.graph_history[key] = []

            self.start_test_btn.config(state='disabled')
            self.stop_test_btn.config(state='normal')

            self.log_message("Prueba iniciada (60s) - Bluetooth HC-06")
            self.update_test_progress()

        except Exception as e:
            messagebox.showerror("Error", str(e))

    def update_test_progress(self):
        if not self.test_in_progress:
            return

        elapsed = time.time() - self.test_start_time
        remaining = max(0, self.test_duration - elapsed)

        if remaining > 0:
            self.progress_label.config(text=f"Tiempo: {int(remaining)}s")
            self.root.after(100, self.update_test_progress)
        else:
            self.finish_test()

    def stop_test(self):
        if self.test_in_progress:
            self.finish_test(manual=True)

    def finish_test(self, manual=False):
        self.test_in_progress = False
        self.progress_label.config(text="")

        try:
            self.serial_port.write(b"STOP\n")
        except:
            pass

        self.start_test_btn.config(state='normal')
        self.stop_test_btn.config(state='disabled')

        if manual:
            self.log_message("Prueba detenida")
        else:
            self.log_message("Prueba completada (60s)")

        if len(self.data_history) > 10:
            self.save_test_data_excel()
        else:
            self.log_message("Muy pocas muestras para guardar")

    def save_test_data_excel(self):
        """Guardar datos en Excel profesional con graficas"""
        try:
            if not os.path.exists("TESTS"):
                os.makedirs("TESTS")

            timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
            filename = f"TESTS/TEST_BT_{timestamp}.xlsx"

            wb = openpyxl.Workbook()

            # ========== HOJA 1: RESUMEN ==========
            ws_summary = wb.active
            ws_summary.title = "Resumen"

            header_fill = PatternFill(start_color="16213E", end_color="16213E", fill_type="solid")
            header_font = Font(color="FFFFFF", bold=True, size=14)
            title_fill = PatternFill(start_color="00D9FF", end_color="00D9FF", fill_type="solid")
            title_font = Font(color="000000", bold=True, size=16)

            ws_summary['A1'] = 'EVALUACION VIDRIOS - BLUETOOTH HC-06'
            ws_summary['A1'].font = title_font
            ws_summary['A1'].fill = title_fill
            ws_summary['A1'].alignment = Alignment(horizontal='center', vertical='center')
            ws_summary.merge_cells('A1:F1')
            ws_summary.row_dimensions[1].height = 30

            ws_summary['A3'] = 'Fecha:'
            ws_summary['B3'] = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
            ws_summary['A4'] = 'Duracion:'
            ws_summary['B4'] = '60 segundos'
            ws_summary['A5'] = 'Muestras:'
            ws_summary['B5'] = len(self.data_history)
            ws_summary['A6'] = 'Conexion:'
            ws_summary['B6'] = 'Bluetooth HC-06'

            for row in range(3, 7):
                ws_summary[f'A{row}'].font = Font(bold=True)

            ws_summary['A8'] = 'PROMEDIOS'
            ws_summary['A8'].font = header_font
            ws_summary['A8'].fill = header_fill
            ws_summary.merge_cells('A8:F8')

            headers = ['Parametro', 'Vidrio 1', 'Vidrio 2', 'Exterior', 'Unidad', 'Rechazo V1']
            for col, header in enumerate(headers, start=1):
                cell = ws_summary.cell(row=9, column=col)
                cell.value = header
                cell.font = Font(bold=True, color="FFFFFF")
                cell.fill = header_fill
                cell.alignment = Alignment(horizontal='center')

            avg_v1_lux = sum(d['data']['v1']['lux'] for d in self.data_history) / len(self.data_history)
            avg_v2_lux = sum(d['data']['v2']['lux'] for d in self.data_history) / len(self.data_history)
            avg_ext_lux = sum(d['data']['ext']['lux'] for d in self.data_history) / len(self.data_history)

            avg_v1_temp = sum(d['data']['v1']['temp'] for d in self.data_history) / len(self.data_history)
            avg_v2_temp = sum(d['data']['v2']['temp'] for d in self.data_history) / len(self.data_history)
            avg_ext_temp = sum(d['data']['ext']['temp'] for d in self.data_history) / len(self.data_history)

            avg_v1_uv = sum(d['data']['v1']['uv'] for d in self.data_history) / len(self.data_history)
            avg_v2_uv = sum(d['data']['v2']['uv'] for d in self.data_history) / len(self.data_history)
            avg_ext_uv = sum(d['data']['ext']['uv'] for d in self.data_history) / len(self.data_history)

            rej_lux = ((avg_ext_lux - avg_v1_lux) / avg_ext_lux * 100) if avg_ext_lux > 0 else 0
            rej_temp = ((avg_ext_temp - avg_v1_temp) / avg_ext_temp * 100) if avg_ext_temp > 0 else 0
            rej_uv = ((avg_ext_uv - avg_v1_uv) / avg_ext_uv * 100) if avg_ext_uv > 0 else 0

            data_rows = [
                ['Luz Visible', f'{avg_v1_lux:.2f}', f'{avg_v2_lux:.2f}', f'{avg_ext_lux:.2f}', 'lux', f'{rej_lux:.1f}%'],
                ['Temperatura', f'{avg_v1_temp:.2f}', f'{avg_v2_temp:.2f}', f'{avg_ext_temp:.2f}', 'C', f'{rej_temp:.1f}%'],
                ['UV', f'{avg_v1_uv:.3f}', f'{avg_v2_uv:.3f}', f'{avg_ext_uv:.3f}', 'mW/cm2', f'{rej_uv:.1f}%']
            ]

            for row_idx, row_data in enumerate(data_rows, start=10):
                for col_idx, value in enumerate(row_data, start=1):
                    cell = ws_summary.cell(row=row_idx, column=col_idx)
                    cell.value = value
                    if col_idx == 1:
                        cell.font = Font(bold=True)
                    cell.alignment = Alignment(horizontal='center')

            ws_summary.column_dimensions['A'].width = 20
            ws_summary.column_dimensions['B'].width = 15
            ws_summary.column_dimensions['C'].width = 15
            ws_summary.column_dimensions['D'].width = 15
            ws_summary.column_dimensions['E'].width = 12
            ws_summary.column_dimensions['F'].width = 20

            # ========== HOJA 2: DATOS COMPLETOS ==========
            ws_data = wb.create_sheet("Datos Completos")

            headers = ['Muestra', 'Tiempo(s)',
                      'Lux_V1', 'IR_V1', 'Temp_V1', 'UV_V1',
                      'Lux_V2', 'IR_V2', 'Temp_V2', 'UV_V2',
                      'Lux_Ext', 'IR_Ext', 'Temp_Ext', 'UV_Ext']

            for col, header in enumerate(headers, start=1):
                cell = ws_data.cell(row=1, column=col)
                cell.value = header
                cell.font = Font(bold=True, color="FFFFFF")
                cell.fill = header_fill
                cell.alignment = Alignment(horizontal='center')

            for idx, entry in enumerate(self.data_history, start=2):
                d = entry['data']
                ws_data.cell(row=idx, column=1, value=idx - 1)
                ws_data.cell(row=idx, column=2, value=round(entry['time'], 1))
                ws_data.cell(row=idx, column=3, value=round(d['v1']['lux'], 2))
                ws_data.cell(row=idx, column=4, value=int(d['v1']['ir']))
                ws_data.cell(row=idx, column=5, value=round(d['v1']['temp'], 2))
                ws_data.cell(row=idx, column=6, value=round(d['v1']['uv'], 3))
                ws_data.cell(row=idx, column=7, value=round(d['v2']['lux'], 2))
                ws_data.cell(row=idx, column=8, value=int(d['v2']['ir']))
                ws_data.cell(row=idx, column=9, value=round(d['v2']['temp'], 2))
                ws_data.cell(row=idx, column=10, value=round(d['v2']['uv'], 3))
                ws_data.cell(row=idx, column=11, value=round(d['ext']['lux'], 2))
                ws_data.cell(row=idx, column=12, value=int(d['ext']['ir']))
                ws_data.cell(row=idx, column=13, value=round(d['ext']['temp'], 2))
                ws_data.cell(row=idx, column=14, value=round(d['ext']['uv'], 3))

                for col in range(1, 15):
                    ws_data.cell(row=idx, column=col).alignment = Alignment(horizontal='center')

            for col in range(1, 15):
                ws_data.column_dimensions[openpyxl.utils.get_column_letter(col)].width = 12

            # ========== HOJA 3: GRAFICAS ==========
            ws_chart = wb.create_sheet("Graficas")

            num_datos = len(self.data_history)
            cats = Reference(ws_data, min_col=2, min_row=2, max_row=num_datos+1)

            # Grafica de Luz
            chart_lux = LineChart()
            chart_lux.title = "Luz Visible (Lux) vs Tiempo"
            chart_lux.style = 2
            chart_lux.y_axis.title = "Lux"
            chart_lux.x_axis.title = "Tiempo (s)"
            chart_lux.width = 20
            chart_lux.height = 12

            data_v1 = Reference(ws_data, min_col=3, min_row=1, max_row=num_datos+1)
            data_v2 = Reference(ws_data, min_col=7, min_row=1, max_row=num_datos+1)
            data_ext = Reference(ws_data, min_col=11, min_row=1, max_row=num_datos+1)

            chart_lux.add_data(data_v1, titles_from_data=True)
            chart_lux.set_categories(cats)
            chart_lux.add_data(data_v2, titles_from_data=True)
            chart_lux.add_data(data_ext, titles_from_data=True)

            chart_lux.series[0].graphicalProperties.line.solidFill = "00D9FF"
            chart_lux.series[0].graphicalProperties.line.width = 25000
            chart_lux.series[0].smooth = True

            chart_lux.series[1].graphicalProperties.line.solidFill = "FF006E"
            chart_lux.series[1].graphicalProperties.line.width = 25000
            chart_lux.series[1].smooth = True

            chart_lux.series[2].graphicalProperties.line.solidFill = "FFBE0B"
            chart_lux.series[2].graphicalProperties.line.width = 25000
            chart_lux.series[2].smooth = True

            ws_chart.add_chart(chart_lux, "A1")

            # Grafica de Temperatura
            chart_temp = LineChart()
            chart_temp.title = "Temperatura (C) vs Tiempo"
            chart_temp.style = 2
            chart_temp.y_axis.title = "Temperatura (C)"
            chart_temp.x_axis.title = "Tiempo (s)"
            chart_temp.width = 20
            chart_temp.height = 12

            data_temp_v1 = Reference(ws_data, min_col=5, min_row=1, max_row=num_datos+1)
            data_temp_v2 = Reference(ws_data, min_col=9, min_row=1, max_row=num_datos+1)
            data_temp_ext = Reference(ws_data, min_col=13, min_row=1, max_row=num_datos+1)

            chart_temp.add_data(data_temp_v1, titles_from_data=True)
            chart_temp.set_categories(cats)
            chart_temp.add_data(data_temp_v2, titles_from_data=True)
            chart_temp.add_data(data_temp_ext, titles_from_data=True)

            chart_temp.series[0].graphicalProperties.line.solidFill = "00D9FF"
            chart_temp.series[0].graphicalProperties.line.width = 25000
            chart_temp.series[0].smooth = True

            chart_temp.series[1].graphicalProperties.line.solidFill = "FF006E"
            chart_temp.series[1].graphicalProperties.line.width = 25000
            chart_temp.series[1].smooth = True

            chart_temp.series[2].graphicalProperties.line.solidFill = "FFBE0B"
            chart_temp.series[2].graphicalProperties.line.width = 25000
            chart_temp.series[2].smooth = True

            ws_chart.add_chart(chart_temp, "A30")

            # Grafica de UV
            chart_uv = LineChart()
            chart_uv.title = "Radiacion UV (mW/cm2) vs Tiempo"
            chart_uv.style = 2
            chart_uv.y_axis.title = "UV (mW/cm2)"
            chart_uv.x_axis.title = "Tiempo (s)"
            chart_uv.width = 20
            chart_uv.height = 12

            data_uv_v1 = Reference(ws_data, min_col=6, min_row=1, max_row=num_datos+1)
            data_uv_v2 = Reference(ws_data, min_col=10, min_row=1, max_row=num_datos+1)
            data_uv_ext = Reference(ws_data, min_col=14, min_row=1, max_row=num_datos+1)

            chart_uv.add_data(data_uv_v1, titles_from_data=True)
            chart_uv.set_categories(cats)
            chart_uv.add_data(data_uv_v2, titles_from_data=True)
            chart_uv.add_data(data_uv_ext, titles_from_data=True)

            chart_uv.series[0].graphicalProperties.line.solidFill = "00D9FF"
            chart_uv.series[0].graphicalProperties.line.width = 25000
            chart_uv.series[0].smooth = True

            chart_uv.series[1].graphicalProperties.line.solidFill = "FF006E"
            chart_uv.series[1].graphicalProperties.line.width = 25000
            chart_uv.series[1].smooth = True

            chart_uv.series[2].graphicalProperties.line.solidFill = "FFBE0B"
            chart_uv.series[2].graphicalProperties.line.width = 25000
            chart_uv.series[2].smooth = True

            ws_chart.add_chart(chart_uv, "A59")

            wb.save(filename)

            self.save_graphs_as_images(timestamp)

            self.log_message(f"Guardado: {filename}")
            messagebox.showinfo("Exito", f"Datos guardados:\n{filename}\n\nVia Bluetooth HC-06")

        except Exception as e:
            self.log_message(f"Error guardando: {str(e)}")
            messagebox.showerror("Error", f"No se pudo guardar: {str(e)}")

    def save_graphs_as_images(self, timestamp):
        """Guardar graficas como PNG"""
        try:
            fig_export = Figure(figsize=(14, 12), facecolor='white', dpi=200)

            ax1 = fig_export.add_subplot(311)
            ax2 = fig_export.add_subplot(312)
            ax3 = fig_export.add_subplot(313)

            times = self.graph_history['time']

            ax1.plot(times, self.graph_history['v1_lux'],
                    color='#00d9ff', linewidth=2.5, label='Vidrio 1', marker='o', markersize=2, markevery=5)
            ax1.plot(times, self.graph_history['v2_lux'],
                    color='#ff006e', linewidth=2.5, label='Vidrio 2', marker='s', markersize=2, markevery=5)
            ax1.plot(times, self.graph_history['ext_lux'],
                    color='#ffbe0b', linewidth=2.5, label='Exterior', marker='^', markersize=2, markevery=5)
            ax1.set_ylabel('Luz Visible (Lux)', fontsize=14, fontweight='bold')
            ax1.set_xlabel('Tiempo (s)', fontsize=12)
            ax1.set_title('Evaluacion Vidrios - Luz (Bluetooth HC-06)', fontsize=16, fontweight='bold', pad=20)
            ax1.legend(loc='best', fontsize=12, framealpha=0.9)
            ax1.grid(True, alpha=0.3, linestyle='--')

            ax2.plot(times, self.graph_history['v1_temp'],
                    color='#00d9ff', linewidth=2.5, label='Vidrio 1', marker='o', markersize=2, markevery=5)
            ax2.plot(times, self.graph_history['v2_temp'],
                    color='#ff006e', linewidth=2.5, label='Vidrio 2', marker='s', markersize=2, markevery=5)
            ax2.plot(times, self.graph_history['ext_temp'],
                    color='#ffbe0b', linewidth=2.5, label='Exterior', marker='^', markersize=2, markevery=5)
            ax2.set_ylabel('Temperatura (C)', fontsize=14, fontweight='bold')
            ax2.set_xlabel('Tiempo (s)', fontsize=12)
            ax2.set_title('Evaluacion Vidrios - Temperatura', fontsize=16, fontweight='bold', pad=20)
            ax2.legend(loc='best', fontsize=12, framealpha=0.9)
            ax2.grid(True, alpha=0.3, linestyle='--')

            ax3.plot(times, self.graph_history['v1_uv'],
                    color='#00d9ff', linewidth=2.5, label='Vidrio 1', marker='o', markersize=2, markevery=5)
            ax3.plot(times, self.graph_history['v2_uv'],
                    color='#ff006e', linewidth=2.5, label='Vidrio 2', marker='s', markersize=2, markevery=5)
            ax3.plot(times, self.graph_history['ext_uv'],
                    color='#ffbe0b', linewidth=2.5, label='Exterior', marker='^', markersize=2, markevery=5)
            ax3.set_ylabel('Radiacion UV (mW/cm2)', fontsize=14, fontweight='bold')
            ax3.set_xlabel('Tiempo (segundos)', fontsize=12, fontweight='bold')
            ax3.set_title('Evaluacion Vidrios - Radiacion UV', fontsize=16, fontweight='bold', pad=20)
            ax3.legend(loc='best', fontsize=12, framealpha=0.9)
            ax3.grid(True, alpha=0.3, linestyle='--')

            fig_export.tight_layout(pad=4)

            graph_filename = f"TESTS/GRAFICAS_BT_{timestamp}.png"
            fig_export.savefig(graph_filename, dpi=200, bbox_inches='tight', facecolor='white')

            self.log_message(f"Graficas PNG: {graph_filename}")

        except Exception as e:
            self.log_message(f"Error graficas: {str(e)}")

    def log_message(self, message):
        timestamp = datetime.now().strftime("%H:%M:%S")
        self.log_text.insert('end', f"[{timestamp}] {message}\n")
        self.log_text.see('end')
        self.root.update_idletasks()


if __name__ == "__main__":
    root = tk.Tk()
    app = VidriosHMI(root)
    root.mainloop()
