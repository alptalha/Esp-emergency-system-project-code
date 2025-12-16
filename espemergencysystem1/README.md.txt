
---

🚨 ESP Emergency System

ESP Emergency System is an ESP32-based emergency alert device designed for situations where immediate notification is critical.

When the user encounters an emergency, pressing a physical button sends an instant Telegram message to predefined contacts. The system is built to remain operational under unstable conditions and continuously monitors itself to prevent silent failures.


---

🎯 Project Goal

The main goal of this project is to provide a simple, fast, and reliable emergency notification method without depending on a smartphone, screen, or complex user interaction.

This system focuses on:

Minimum user action (single button press)

Maximum reliability

Continuous self-checking



---

⚙️ Features

📲 Telegram message alert system

🧠 Crash & reset detection and reporting

📡 Non-blocking WiFi connection monitoring

🔄 Internal health checks to prevent system lockups

⚡ Designed for long-running, unattended operation



---

🔍 System Overview

The device runs continuously without blocking delays.

WiFi connection is monitored without freezing the main loop.

Any unexpected crash or reset is detected and reported.

On emergency button press, a Telegram alert is sent instantly.



---

🧩 Hardware Requirements

ESP32

Push button

Power source (battery or adapter)



---

✅ Project Status

Stable
This project has been designed with stability as a priority and is suitable for real-world usage scenarios where reliability matters more than feature count.


---

📝 Design Philosophy

This project intentionally avoids unnecessary complexity.
In emergency systems, predictability and stability are more important than advanced features.


---



