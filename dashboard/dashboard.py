#!/usr/bin/env python3
"""
UDP Plus Dashboard - Visualization for benchmark results
"""

import json
import sys
import os
import matplotlib.pyplot as plt
import matplotlib.dates as mdates
from datetime import datetime
import subprocess

def parse_benchmark_output(output):
    """Parse benchmark output and extract metrics"""
    metrics = {
        'throughput': {},
        'latency': {},
        'retransmissions': {}
    }
    
    lines = output.split('\n')
    current_section = None
    
    for line in lines:
        if 'Throughput:' in line:
            try:
                value = float(line.split(':')[1].strip().split()[0])
                if 'Client' in line:
                    metrics['throughput']['client'] = value
                elif 'Server' in line:
                    metrics['throughput']['server'] = value
            except:
                pass
        elif 'Retransmissions:' in line:
            try:
                parts = line.split(':')[1].strip().split()
                metrics['retransmissions']['count'] = int(parts[0])
                if len(parts) > 1 and '%' in parts[1]:
                    metrics['retransmissions']['percentage'] = float(parts[1].rstrip('%'))
            except:
                pass
        elif 'Smoothed RTT:' in line:
            try:
                value = float(line.split(':')[1].strip().split()[0])
                metrics['latency']['rtt'] = value
            except:
                pass
        elif 'Avg:' in line and 'ms' in line:
            try:
                value = float(line.split(':')[1].strip().split()[0])
                metrics['latency']['avg'] = value
            except:
                pass
        elif 'P50:' in line:
            try:
                value = float(line.split(':')[1].strip().split()[0])
                metrics['latency']['p50'] = value
            except:
                pass
        elif 'P99:' in line:
            try:
                value = float(line.split(':')[1].strip().split()[0])
                metrics['latency']['p99'] = value
            except:
                pass
    
    return metrics

def run_benchmark():
    """Run benchmark and capture output"""
    print("Running benchmarks...")
    try:
        result = subprocess.run(
            ['./benchmark_udp_plus'],
            capture_output=True,
            text=True,
            cwd=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        )
        return result.stdout
    except Exception as e:
        print(f"Error running benchmark: {e}")
        return ""

def create_dashboard(metrics):
    """Create visualization dashboard"""
    fig, axes = plt.subplots(2, 2, figsize=(12, 10))
    fig.suptitle('UDP Plus Performance Dashboard', fontsize=16, fontweight='bold')
    
    # Throughput chart
    ax1 = axes[0, 0]
    if 'throughput' in metrics and metrics['throughput']:
        labels = []
        values = []
        if 'client' in metrics['throughput']:
            labels.append('Client')
            values.append(metrics['throughput']['client'])
        if 'server' in metrics['throughput']:
            labels.append('Server')
            values.append(metrics['throughput']['server'])
        
        if values:
            ax1.bar(labels, values, color=['#3498db', '#2ecc71'])
            ax1.set_ylabel('Throughput (Mbps)')
            ax1.set_title('Throughput Performance')
            ax1.grid(True, alpha=0.3)
    
    # Latency chart
    ax2 = axes[0, 1]
    if 'latency' in metrics and metrics['latency']:
        latency_data = []
        labels = []
        if 'avg' in metrics['latency']:
            latency_data.append(metrics['latency']['avg'])
            labels.append('Avg')
        if 'p50' in metrics['latency']:
            latency_data.append(metrics['latency']['p50'])
            labels.append('P50')
        if 'p99' in metrics['latency']:
            latency_data.append(metrics['latency']['p99'])
            labels.append('P99')
        if 'rtt' in metrics['latency']:
            latency_data.append(metrics['latency']['rtt'])
            labels.append('RTT')
        
        if latency_data:
            ax2.bar(labels, latency_data, color='#e74c3c')
            ax2.set_ylabel('Latency (ms)')
            ax2.set_title('Latency Metrics')
            ax2.grid(True, alpha=0.3)
    
    # Retransmission chart
    ax3 = axes[1, 0]
    if 'retransmissions' in metrics and metrics['retransmissions']:
        if 'percentage' in metrics['retransmissions']:
            percentage = metrics['retransmissions']['percentage']
            ax3.pie([100 - percentage, percentage], 
                   labels=['Success', 'Retransmitted'],
                   colors=['#2ecc71', '#e74c3c'],
                   autopct='%1.1f%%',
                   startangle=90)
            ax3.set_title(f'Packet Delivery (Retransmission: {percentage:.2f}%)')
        elif 'count' in metrics['retransmissions']:
            count = metrics['retransmissions']['count']
            ax3.bar(['Retransmissions'], [count], color='#e74c3c')
            ax3.set_ylabel('Count')
            ax3.set_title('Packet Retransmissions')
            ax3.grid(True, alpha=0.3)
    
    # Summary statistics
    ax4 = axes[1, 1]
    ax4.axis('off')
    
    summary_text = "Performance Summary\n\n"
    if 'throughput' in metrics and 'client' in metrics['throughput']:
        summary_text += f"Throughput: {metrics['throughput']['client']:.2f} Mbps\n"
    if 'latency' in metrics and 'avg' in metrics['latency']:
        summary_text += f"Avg Latency: {metrics['latency']['avg']:.2f} ms\n"
    if 'latency' in metrics and 'p99' in metrics['latency']:
        summary_text += f"P99 Latency: {metrics['latency']['p99']:.2f} ms\n"
    if 'retransmissions' in metrics and 'percentage' in metrics['retransmissions']:
        summary_text += f"Retransmission Rate: {metrics['retransmissions']['percentage']:.2f}%\n"
    
    summary_text += f"\nGenerated: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}"
    
    ax4.text(0.1, 0.5, summary_text, fontsize=12, 
             verticalalignment='center', family='monospace')
    
    plt.tight_layout()
    
    # Save dashboard
    output_file = 'udp_plus_dashboard.png'
    plt.savefig(output_file, dpi=150, bbox_inches='tight')
    print(f"Dashboard saved to {output_file}")
    
    # Also show if running interactively
    if sys.stdout.isatty():
        plt.show()
    else:
        plt.close()

def main():
    print("UDP Plus Dashboard")
    print("=================\n")
    
    # Check if benchmark output is provided as argument
    if len(sys.argv) > 1:
        with open(sys.argv[1], 'r') as f:
            output = f.read()
    else:
        # Run benchmark
        output = run_benchmark()
        if not output:
            print("No benchmark output available. Run benchmarks first.")
            return 1
    
    # Parse metrics
    metrics = parse_benchmark_output(output)
    
    # Create dashboard
    create_dashboard(metrics)
    
    # Save metrics as JSON
    with open('metrics.json', 'w') as f:
        json.dump(metrics, f, indent=2)
    print("Metrics saved to metrics.json")
    
    return 0

if __name__ == '__main__':
    sys.exit(main())





