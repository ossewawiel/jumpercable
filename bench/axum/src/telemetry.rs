use opentelemetry::{global, trace::TracerProvider};
use opentelemetry_sdk::{
    propagation::TraceContextPropagator,
    trace::{Sampler, SdkTracerProvider},
};
use tracing_subscriber::{EnvFilter, Layer, layer::SubscriberExt, util::SubscriberInitExt};

use crate::settings::Error;

/// Logs go to standard output as JSON, and spans to the collector in batches.
pub fn start(sampler_ratio: f64) -> Result<SdkTracerProvider, Error> {
    global::set_text_map_propagator(TraceContextPropagator::new());
    let provider = SdkTracerProvider::builder()
        .with_sampler(Sampler::ParentBased(Box::new(Sampler::TraceIdRatioBased(sampler_ratio))))
        .with_batch_exporter(opentelemetry_otlp::SpanExporter::builder().with_tonic().build()?)
        .build();
    let level = || EnvFilter::try_from_default_env().unwrap_or_else(|_| EnvFilter::new("info"));
    tracing_subscriber::registry()
        .with(tracing_subscriber::fmt::layer().json().with_filter(level()))
        .with(
            tracing_opentelemetry::layer()
                .with_tracer(provider.tracer("fruits"))
                .with_filter(EnvFilter::new("info,otel::tracing=trace")),
        )
        .init();
    Ok(provider)
}
