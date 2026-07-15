# Radiotherapy-communication-device
Bluetooth-based communication device enabling nonverbal patient-clinician interaction during radiotherapy treatment.

This project was developed as part of Rice University's Engineering Design course in collaboration with MD Anderson Cancer Center.

## Motivation

During radiotherapy, patients remain isolated inside the treatment room while clinicians monitor them remotely. Existing communication methods rely primarily on verbal instructions, which can present challenges for hearing-impaired patients.

Our goal was to design an affordable wearable system that enables two-way nonverbal communication without interfering with the treatment process.

## Features

- Bluetooth Low Energy communication between wearable devices
- Haptic vibration feedback
- Therapist-controlled instruction interface
- Motion-based emergency alert triggered by patient movement
- Rechargeable battery-powered embedded system

## Hardware

- Adafruit ItsyBitsy nRF52840 Express
- Bluetooth Low Energy (BLE)
- LSM303AGR accelerometer
- Vibration motors
- Lithium-ion battery

## Software

The firmware was written in C++ using the Arduino framework.

Key responsibilities included:

- BLE service implementation
- Device pairing and communication
- Vibration command handling
- Accelerometer-based emergency detection
- Event-driven communication between patient and therapist devices
